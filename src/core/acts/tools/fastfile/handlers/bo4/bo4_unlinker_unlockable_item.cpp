#include <includes.hpp>
#include <tools/fastfile/handlers/handler_game_bo4.hpp>
#include <tools/fastfile/handlers/bo4/bo4_unlinker_scriptbundle.hpp>
#include <core/hashes/raw_file_extractor.hpp>
#include <tools/utils/data_utils.hpp>
#include <tools/fastfile/bo4_unlockable_item.hpp>

namespace {
    using namespace fastfile::handlers::bo4;
    using namespace games::bo4::pool;
    using namespace fastfile::bo4unlockable;

    enum itemGroup_t : uint32_t {};
    enum loadoutSlot_t : uint32_t {};
    enum eAttachment : uint32_t {};

    struct UnlockableItem {
        const char* nameStr;
        XHash name;
        XHash displayName;
        XHash displayNameShort;
        XHash description;
        XHash wzDescription;
        XHash zmDescription;
        GfxImage* previewImage;
        GfxImage* previewImageLarge;
        GfxImage* wzPreviewImage;
        GfxImage* wzPreviewImageLarge;
        GfxImage* zmPreviewImage;
        GfxImage* zmPreviewImageLarge;
        uint32_t globalItemIndex;
        uint32_t itemIndex;
        int32_t scoreToUnlock;
        int32_t lowestScoreToUnlockAllowed;
        uint64_t unka8;
        uint32_t unkb0;
        int32_t allocation;
        int32_t modes;
        int32_t unkbc[4];
        bool isNullItem;
        bool isPassive;
        bool isValid;
        bool isLootItem;
        bool attributeItems;
        uint32_t unkd4;
        loadoutSlot_t loadoutSlotIndex;
        itemGroup_t itemGroupIndex;
        uint32_t nameHash;
        uint32_t refHash;
        uint32_t unke8;
        uint32_t unkec;
        uint32_t attachmentsCount;
        uint32_t unkf4;
        eAttachment* attachments;
        uint32_t specialtiesCount;
        ScrString_t* specialties;
        uint32_t unk0xB7DA65F4_count;
        ScrString_t* unk0xB7DA65F4;
        scriptbundle::SB_ObjectsArray bundle;
    };
    static_assert(sizeof(UnlockableItem) == 0x140);

    struct UnlockableItemTable {
        XHash name;
        uint32_t unk10;
        uint32_t count1;
        UnlockableItem** elements1;
        uint32_t unk20;
        uint32_t gadgets;
        uint32_t bubblegumpack;
        uint32_t speciality;
        uint32_t talisman;
        uint32_t talent;
        uint32_t bonuscard;
        uint32_t unk3c;
        uint32_t count2;
        uint32_t unk44;
        UnlockableItem** elements2;
    };
    static_assert(sizeof(UnlockableItemTable) == 0x50);

    class ImplWorker : public Worker {
        void Unlink(fastfile::FastFileOption& opt, void* ptr) {

            UnlockableItem& asset{ *(UnlockableItem*)ptr };

            std::filesystem::path outFile{ opt.m_output / "bo4" / "source" / "tables" / "unlockableitem" /
                                           std::format("{}.json", hashutils::ExtractTmp("file", asset.name.name)) };
            std::filesystem::create_directories(outFile.parent_path());

            BO4JsonWriter json{};

            LOG_OPT_INFO("Dump unlockableitem {}", outFile.string());

            json.BeginObject();

            json.WriteFieldValueXHash("name", asset.name);
            json.WriteFieldValueString("nameStr", asset.nameStr);
            json.WriteFieldValueXHash("displayName", asset.displayName);
            json.WriteFieldValueXHash("displayNameShort", asset.displayNameShort);
            json.WriteFieldValueXHash("description", asset.description);
            json.WriteFieldValueXHash("wzDescription", asset.wzDescription);
            json.WriteFieldValueXHash("zmDescription", asset.zmDescription);
            if (asset.nameHash)
                json.WriteFieldValueHash("nameHash", asset.nameHash);
            if (asset.refHash)
                json.WriteFieldValueHash("refHash", asset.refHash);
            json.WriteFieldValueXAsset("previewImage", XAssetType::ASSET_TYPE_IMAGE, asset.previewImage);
            json.WriteFieldValueXAsset("previewImageLarge", XAssetType::ASSET_TYPE_IMAGE, asset.previewImageLarge);
            json.WriteFieldValueXAsset("wzPreviewImage", XAssetType::ASSET_TYPE_IMAGE, asset.wzPreviewImage);
            json.WriteFieldValueXAsset("wzPreviewImageLarge", XAssetType::ASSET_TYPE_IMAGE, asset.wzPreviewImageLarge);
            json.WriteFieldValueXAsset("zmPreviewImage", XAssetType::ASSET_TYPE_IMAGE, asset.zmPreviewImage);
            json.WriteFieldValueXAsset("zmPreviewImageLarge", XAssetType::ASSET_TYPE_IMAGE, asset.zmPreviewImageLarge);
            json.WriteFieldValueNumber("globalItemIndex", asset.globalItemIndex);
            json.WriteFieldValueNumber("itemIndex", asset.itemIndex);
            json.WriteFieldValueNumber("scoreToUnlock", asset.scoreToUnlock);
            json.WriteFieldValueNumber("lowestScoreToUnlockAllowed", asset.lowestScoreToUnlockAllowed);
            json.WriteFieldValueNumber("allocation", asset.allocation);
            json.WriteFieldValueNumber("modes", asset.modes);
            if (asset.loadoutSlotIndex >= ACTS_ARRAYSIZE(loadoutSlotNames)) {
                json.WriteFieldValueNumber("loadoutSlotIndex", (uint32_t)asset.loadoutSlotIndex);
            } else {
                json.WriteFieldValueString("loadoutSlotIndex", loadoutSlotNames[asset.loadoutSlotIndex]);
            }
            json.WriteFieldValueBool("isNullItem", asset.isNullItem);
            json.WriteFieldValueBool("isPassive", asset.isPassive);
            json.WriteFieldValueBool("isValid", asset.isValid);
            json.WriteFieldValueBool("isLootItem", asset.isLootItem);
            json.WriteFieldValueBool("attributeItems", asset.attributeItems);
            if (asset.unke8)
                json.WriteFieldValueNumber("unke8", asset.unke8);
            if (asset.unkec)
                json.WriteFieldValueNumber("unkec", asset.unkec);

            for (size_t i = 0; i < eModes::MODE_COUNT; i++) {
                if (asset.unkbc[i]) {
                    json.WriteFieldValueNumber(utils::va("unkbc_%s", GetEModeName((eModes)i)), asset.unkbc[i]);
                }
            }

            json.WriteFieldValueUnknown("unka8", asset.unka8);
            json.WriteFieldValueUnknown("unkb0", asset.unkb0);
            json.WriteFieldValueUnknown("unkd4", asset.unkd4);
            json.WriteFieldValueUnknown("unkf4", asset.unkf4);

            if (asset.itemGroupIndex >= ACTS_ARRAYSIZE(itemGroupNames)) {
                json.WriteFieldValueNumber("itemGroupIndex", (uint32_t)asset.itemGroupIndex);
            } else {
                json.WriteFieldValueString("itemGroupIndex", itemGroupNames[asset.itemGroupIndex]);
            }

            if (asset.attachments) {
                json.WriteFieldNameString("attachments");
                json.BeginArray();
                for (size_t i = 0; i < asset.attachmentsCount; i++) {
                    json.WriteValueString(
                        asset.attachments[i] >= ACTS_ARRAYSIZE(attachmentsNames)
                            ? "<invalid>"
                            : attachmentsNames[asset.attachments[i]]
                    );
                }
                json.EndArray();
            }

            json.WriteFieldValueScrStringArray("specialties", asset.specialtiesCount, asset.specialties);
            json.WriteFieldValueScrStringArray(0xB7DA65F4, asset.unk0xB7DA65F4_count, asset.unk0xB7DA65F4);

            scriptbundle::WriteObject(json, "bundle", asset.bundle);

            json.EndObject();

            if (!json.WriteToFile(outFile)) {
                LOG_ERROR("Error when dumping {}", outFile.string());
            }
        }
    };

    class ImplTableWorker : public Worker {
        void Unlink(fastfile::FastFileOption& opt, void* ptr) {

            UnlockableItemTable& asset{ *(UnlockableItemTable*)ptr };

            std::filesystem::path outFile{ opt.m_output / "bo4" / "source" / "tables" / "unlockableitem" / "table" /
                                           std::format("{}.json", hashutils::ExtractTmp("file", asset.name.name)) };
            std::filesystem::create_directories(outFile.parent_path());

            BO4JsonWriter json{};

            LOG_OPT_INFO("Dump unlockableitemtable {}", outFile.string());

            json.BeginObject();

            json.WriteFieldValueXHash("name", asset.name);
            json.WriteFieldValueNumber("gadgets", asset.gadgets);
            json.WriteFieldValueNumber("bubblegumpack", asset.bubblegumpack);
            json.WriteFieldValueNumber("speciality", asset.speciality);
            json.WriteFieldValueNumber("talisman", asset.talisman);
            json.WriteFieldValueNumber("talent", asset.talent);
            json.WriteFieldValueNumber("bonuscard", asset.bonuscard);

            json.WriteFieldValueNumber("unk10", asset.unk10);
            json.WriteFieldValueNumber("unk3c", asset.unk3c);
            json.WriteFieldValueUnknown("unk20", asset.unk20);
            json.WriteFieldValueUnknown("unk44", asset.unk44);

            json.WriteFieldValueXAssetArray(
                "elements1",
                XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM,
                asset.count1,
                asset.elements1
            );
            // the items by global index: most of the count2 slots are empty
            json.WriteFieldValueNumber("count2", asset.count2);
            json.WriteFieldNameString("elements2");
            json.BeginObject();
            for (size_t i = 0; asset.elements2 && i < asset.count2; i++) {
                if (asset.elements2[i]) {
                    json.WriteFieldNameString(utils::va("%llu", (uint64_t)i));
                    json.WriteValueHash(asset.elements2[i]->name);
                }
            }
            json.EndObject();
            json.EndObject();

            if (!json.WriteToFile(outFile)) {
                LOG_ERROR("Error when dumping {}", outFile.string());
            }
        }
    };

    utils::MapAdder<ImplWorker, XAssetType, Worker> impl{ GetWorkers(), XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM };
    utils::MapAdder<ImplTableWorker, XAssetType, Worker> implt{ GetWorkers(),
                                                                XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM_TABLE };
} // namespace