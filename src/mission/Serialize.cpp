#include "mission/Serialize.h"

#include "Debug.h"
#include "mission/Engine.h"

namespace nffa::mission {
    namespace {
        constexpr std::uint32_t kType = 'NFFA';
        constexpr std::uint32_t kVersion = 1;

        void OnSave(SKSE::SerializationInterface* intf) {
            const auto json = Engine::Get().ToJson().dump();
            if (!intf->OpenRecord(kType, kVersion)) {
                return;
            }
            const std::uint32_t len = static_cast<std::uint32_t>(json.size());
            intf->WriteRecordData(&len, sizeof(len));
            if (len) {
                intf->WriteRecordData(json.data(), len);
            }
        }

        void OnLoad(SKSE::SerializationInterface* intf) {
            std::uint32_t type = 0, version = 0, length = 0;
            while (intf->GetNextRecordInfo(type, version, length)) {
                if (type != kType) {
                    continue;
                }
                std::uint32_t len = 0;
                if (length < sizeof(len) || !intf->ReadRecordData(&len, sizeof(len))) {
                    continue;
                }
                std::string json(len, '\0');
                if (len && !intf->ReadRecordData(json.data(), len)) {
                    continue;
                }
                try {
                    Engine::Get().FromJson(nlohmann::json::parse(json));
                } catch (...) {
                    logger::error("Failed to parse NFFAdventures cosave JSON");
                }
            }
        }

        void OnRevert(SKSE::SerializationInterface*) { Engine::Get().ResetAll(); }
    }

    void RegisterSerialization() {
        auto* ser = SKSE::GetSerializationInterface();
        if (!ser) {
            return;
        }
        ser->SetUniqueID(kType);
        ser->SetSaveCallback(OnSave);
        ser->SetLoadCallback(OnLoad);
        ser->SetRevertCallback(OnRevert);
    }
}
