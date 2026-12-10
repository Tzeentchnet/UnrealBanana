#include "JsonResponseScanner.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Misc/Base64.h"

namespace NanoBanana::Json
{
    TSharedPtr<FJsonObject> Parse(const FString& Body)
    {
        TSharedPtr<FJsonObject> Obj;
        TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
        if (FJsonSerializer::Deserialize(Reader, Obj) && Obj.IsValid())
        {
            return Obj;
        }
        return nullptr;
    }

    FString Serialize(const TSharedRef<FJsonObject>& Obj)
    {
        FString Out;
        TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
            TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
        FJsonSerializer::Serialize(Obj, Writer);
        return Out;
    }

    static void TryDecodeInlineDataObject(const TSharedPtr<FJsonObject>& Inline, TArray<TArray<uint8>>& Out)
    {
        if (!Inline.IsValid()) return;
        FString Mime;
        if (!Inline->TryGetStringField(TEXT("mimeType"), Mime))
        {
            Inline->TryGetStringField(TEXT("mime_type"), Mime);
        }
        FString DataB64;
        if (Inline->TryGetStringField(TEXT("data"), DataB64) && (Mime.IsEmpty() || Mime.StartsWith(TEXT("image/"))))
        {
            TArray<uint8> Img;
            if (FBase64::Decode(DataB64, Img) && Img.Num() > 0)
            {
                Out.Add(MoveTemp(Img));
            }
        }
    }

    void CollectInlineImages(const TSharedPtr<FJsonObject>& Obj, TArray<TArray<uint8>>& Out)
    {
        if (!Obj.IsValid()) return;

        bool bThought = false;
        if (Obj->TryGetBoolField(TEXT("thought"), bThought) && bThought)
        {
            return; // Interim "thinking" image, not a result.
        }

        const TSharedPtr<FJsonObject>* Inline = nullptr;
        if (Obj->TryGetObjectField(TEXT("inlineData"), Inline) || Obj->TryGetObjectField(TEXT("inline_data"), Inline))
        {
            TryDecodeInlineDataObject(*Inline, Out);
        }

        FString B64;
        if (Obj->TryGetStringField(TEXT("b64_json"), B64) || Obj->TryGetStringField(TEXT("bytesBase64"), B64))
        {
            TArray<uint8> Img;
            if (FBase64::Decode(B64, Img) && Img.Num() > 0)
            {
                Out.Add(MoveTemp(Img));
            }
        }

        for (const auto& KVP : Obj->Values)
        {
            if (KVP.Key == TEXT("inlineData") || KVP.Key == TEXT("inline_data")) continue; // already handled
            const TSharedPtr<FJsonValue>& Val = KVP.Value;
            if (!Val.IsValid()) continue;
            if (Val->Type == EJson::Object)
            {
                CollectInlineImages(Val->AsObject(), Out);
            }
            else if (Val->Type == EJson::Array)
            {
                for (const TSharedPtr<FJsonValue>& Elem : Val->AsArray())
                {
                    if (Elem.IsValid() && Elem->Type == EJson::Object)
                    {
                        CollectInlineImages(Elem->AsObject(), Out);
                    }
                }
            }
        }
    }

    void CollectInlineImagesFromResponseBody(const FString& Body, TArray<TArray<uint8>>& Out)
    {
        CollectInlineImages(Parse(Body), Out);
    }

    bool TryGetStringPath(const TSharedPtr<FJsonObject>& Root, const FString& Path, FString& Out)
    {
        TArray<FString> Keys;
        Path.ParseIntoArray(Keys, TEXT("."));
        TSharedPtr<FJsonValue> Cur;
        if (Root.IsValid()) Cur = MakeShared<FJsonValueObject>(Root);
        for (const FString& Key : Keys)
        {
            if (!Cur.IsValid()) return false;
            if (Cur->Type == EJson::Object)
            {
                Cur = Cur->AsObject()->TryGetField(Key);
            }
            else if (Cur->Type == EJson::Array && Key.IsNumeric())
            {
                const TArray<TSharedPtr<FJsonValue>>& Arr = Cur->AsArray();
                const int32 Idx = FCString::Atoi(*Key);
                Cur = Arr.IsValidIndex(Idx) ? Arr[Idx] : nullptr;
            }
            else
            {
                return false;
            }
        }
        return Cur.IsValid() && Cur->TryGetString(Out);
    }
}
