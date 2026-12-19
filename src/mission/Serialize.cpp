#include "mission/Serialize.h"

#include "Debug.h"
#include "mission/Engine.h"

namespace nffa::mission {
    namespace {
        constexpr std::uint32_t kType = 'NFFA';
        constexpr std::uint32_t kVersion = 3;  // + mutations ledger (additive JSON)
        constexpr std::uint32_t kMaxJsonBytes = 8u * 1024u * 1024u;

        void OnSave(SKSE::SerializationInterface* intf) {
            const auto json = Engine::Get().ToJson().dump(-1, ' ', false,
                nlohmann::json::error_handler_t::replace);  // a name in a bad encoding must not lose the save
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
                if (version > kVersion) {
                    logger::error("Cosave version {} newer than supported {}", version, kVersion);
                    continue;
                }
                std::uint32_t len = 0;
                if (length < sizeof(len) || !intf->ReadRecordData(&len, sizeof(len))) {
                    continue;
                }
                if (len > kMaxJsonBytes || len > length - sizeof(len)) {
                    logger::error("Cosave JSON length {} rejected", len);
                    continue;
                }
                std::string json(len, '\0');
                if (len && !intf->ReadRecordData(json.data(), len)) {
                    continue;
                }
                try {
                    auto parsed = nlohmann::json::parse(json);
                    Engine::Get().FromJson(parsed);
                    Engine::Get().ReconcileAfterLoad();
                } catch (const std::exception& e) {
                    logger::error("Failed to parse NFFAdventures cosave JSON: {}", e.what());
                } catch (...) {
                    logger::error("Failed to parse NFFAdventures cosave JSON");
                }
            }
        }

        void OnRevert(SKSE::SerializationInterface*) { Engine::Get().RevertForLoad(); }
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
