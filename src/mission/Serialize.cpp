#include "mission/Serialize.h"

#include "Debug.h"
#include "mission/Engine.h"
#include "portrait/Stage.h"

namespace nffa::mission {
    namespace {
        constexpr std::uint32_t kType = 'NFFA';
        constexpr std::uint32_t kVersion = 3;  // + mutations ledger (additive JSON)
        constexpr std::uint32_t kCopiesType = 'COPY';  // photo booth copies; older versions skip it
        constexpr std::uint32_t kCopiesVersion = 1;
        constexpr std::uint32_t kMaxJsonBytes = 8u * 1024u * 1024u;

        void SaveCopies(SKSE::SerializationInterface* intf) {
            const auto words = portrait::Stage::Get().LedgerWords();
            if (words.empty() || !intf->OpenRecord(kCopiesType, kCopiesVersion)) {
                return;
            }
            intf->WriteRecordData(words.data(), static_cast<std::uint32_t>(words.size() * sizeof(words[0])));
        }

        void LoadCopies(SKSE::SerializationInterface* intf, std::uint32_t version, std::uint32_t length) {
            if (version > kCopiesVersion || length > portrait::CopyLedger::kMax * sizeof(portrait::CopyRecord)) {
                logger::error("Booth copy record rejected (version {}, {} bytes)", version, length);
                return;
            }
            std::vector<std::uint32_t> words(length / sizeof(std::uint32_t));
            const auto bytes = static_cast<std::uint32_t>(words.size() * sizeof(std::uint32_t));
            if (!bytes || intf->ReadRecordData(words.data(), bytes) != bytes) {
                return;
            }
            // Load order may have changed. An NPC whose mod is gone becomes 0, and its record is dropped.
            for (auto& id : words) {
                if (RE::FormID now = 0; intf->ResolveFormID(id, now)) {
                    id = now;
                } else {
                    id = 0;
                }
            }
            portrait::Stage::Get().LoadLedger(words);
        }

        void OnSave(SKSE::SerializationInterface* intf) {
            SaveCopies(intf);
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
                if (type == kCopiesType) {
                    LoadCopies(intf, version, length);
                    continue;
                }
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

        void OnRevert(SKSE::SerializationInterface*) {
            Engine::Get().RevertForLoad();
            portrait::Stage::Get().Revert();
        }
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
