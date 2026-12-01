#include <includes.hpp>
#include <tools/fastfile/linkers/linker_bo4.hpp>
#include <tools/fastfile/linkers/bo4/linker_bo4_scriptbundle.hpp>
#include <tools/fastfile/bo4_unlockable_item.hpp>

/*
 * Unlockable items (elixirs, talismans, perks, weapons, gear... of the create a class menus, asset type 0x74) and their
 * table (0x75), the bo4 unlockable item unlinker's json. The retail layouts (their loaders in the retail dump):
 *
 * UnlockableItem, 0x140 (sub_142E305A0): 0x00 its name as a string, 0x08 name, 0x18 display name, 0x28 short name, 0x38
 * description, 0x48 its Blackout one, 0x58 its zombies one, 0x68..0x98 6 images, 0x98 global index, 0x9C index in its
 * group, 0xA0 and 0xA4 scores to unlock, 0xB4 allocation, 0xB8 modes (a bit each), 0xCC..0xD1 flags, 0xD8 loadout slot,
 * 0xDC item group, 0xE0 dlc, 0xE4 the string name's hash (BG_UnlockablesGetItemIndexFromRef compares it), 0xF0 and 0xF8
 * attachments, 0x100 and 0x108 specialties, 0x110 and 0x118 script strings, 0x120 its bundle (SB_ObjectsArray).
 * UnlockableItemTable, 0x50 (sub_142E30B40): 0x00 name, 0x14 and 0x18 the items (found by name), 0x24..0x38 the first
 * global index of each group (an item's global index is its group's plus its own), 0x40 and 0x48 the items by global
 * index, null for none.
 *
 * In the zone (the loaders' order): the header (temp), then (virtual) the name, the images by name, the arrays, the
 * bundle; a table's items by name, both lists.
 *
 * An item: the unlinker's keys; the refHash is made from nameStr. An image is "#name" of this zone or another.
 * A table: "elements1": [ "#item", ... ], "elements2": { "<global index>": "#item", ... }, and "items": [ item files ] for
 * items of this zone added to both (their global index from their json, refused if it's taken).
 */
namespace {
    using namespace fastfile::linker::bo4;
    using namespace fastfile::bo4unlockable;

    struct UnlockableItem {
        const char* nameStr;
        XHash name;
        XHash displayName;
        XHash displayNameShort;
        XHash description;
        XHash wzDescription;
        XHash zmDescription;
        void* images[6];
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
        uint32_t loadoutSlotIndex;
        uint32_t itemGroupIndex;
        uint32_t nameHash;
        uint32_t refHash;
        uint32_t unke8;
        uint32_t unkec;
        uint32_t attachmentsCount;
        uint32_t unkf4;
        uint32_t* attachments;
        uint32_t specialtiesCount;
        ScrString_t* specialties;
        uint32_t stringsCount;
        ScrString_t* strings;
        scriptbundle::SB_ObjectsArray bundle;
    };
    static_assert(sizeof(UnlockableItem) == 0x140);

    struct UnlockableItemTable {
        XHash name;
        uint32_t unk10;
        uint32_t count1;
        void** elements1;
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
        void** elements2;
    };
    static_assert(sizeof(UnlockableItemTable) == 0x50);

    // the game's runtime items of a mode (sub_1406A64B0)
    constexpr uint32_t MAX_GLOBAL_ITEMS = 0x400;

    const char* const IMAGE_KEYS[]{ "previewImage", "previewImageLarge", "wzPreviewImage", "wzPreviewImageLarge", "zmPreviewImage", "zmPreviewImageLarge" };
    const char* const MODE_KEYS[]{ "unkbc_ZOMBIES", "unkbc_MULTIPLAYER", "unkbc_CAMPAIGN", "unkbc_WARZONE" };

    const rapidjson::Value* Member(const rapidjson::Value& v, const char* name) {
        if (!v.IsObject()) {
            return nullptr;
        }
        auto it{ v.FindMember(name) };
        return it == v.MemberEnd() || it->value.IsNull() ? nullptr : &it->value;
    }

    // a dumped name's flag bit off
    std::string CleanName(const std::string& val) {
        std::string s{ val.size() && (val[0] == '#' || val[0] == ',') ? val.substr(1) : val };
        if (s.starts_with("hash_")) {
            return std::format("hash_{:x}", std::strtoull(s.data() + 5, nullptr, 16) & hash::MASK63);
        }
        return s;
    }

    // a number, "#hash_x", or bytes as the unlinker writes unknown values ("[...] 02 00 00 00")
    uint64_t Integer(const rapidjson::Value& root, const char* key, uint64_t def = 0) {
        const rapidjson::Value* v{ Member(root, key) };
        if (!v) {
            return def;
        }
        if (v->IsBool()) {
            return v->GetBool();
        }
        if (v->IsUint64()) {
            return v->GetUint64();
        }
        if (v->IsInt64()) {
            return (uint64_t)v->GetInt64();
        }
        if (v->IsNumber()) {
            return (uint64_t)(int64_t)v->GetDouble();
        }
        if (!v->IsString()) {
            return def;
        }
        std::string s{ v->GetString() };
        if (s.starts_with("#hash_")) {
            return std::strtoull(s.data() + 6, nullptr, 16);
        }
        if (size_t end{ s.find(']') }; end != std::string::npos) {
            uint64_t val{};
            size_t shift{};
            for (const char* c{ s.data() + end + 1 }; *c && shift < 64; shift += 8) {
                char* next{};
                uint64_t b{ std::strtoull(c, &next, 16) };
                if (next == c) {
                    break;
                }
                val |= (b & 0xFF) << shift;
                c = next;
            }
            return val;
        }
        return std::strtoull(s.data(), nullptr, 0);
    }

    template<size_t Count>
    bool EnumValue(const rapidjson::Value& root, const char* key, const char* const (&names)[Count], uint32_t& out) {
        const rapidjson::Value* v{ Member(root, key) };
        if (v && v->IsString()) {
            for (uint32_t i = 0; i < Count; i++) {
                if (!_strcmpi(names[i], v->GetString())) {
                    out = i;
                    return true;
                }
            }
            return false;
        }
        out = (uint32_t)Integer(root, key, 0xFFFFFFFF);
        return true;
    }

    // the 32-bit hash the game finds an item by its string name with
    uint32_t RefHash(const std::string& ref) {
        uint32_t h{ 0x1505 };
        for (char c : ref) {
            h = h * 0x21 + (uint32_t)std::tolower((unsigned char)c);
        }
        return h;
    }

    class UnlockableItemLinker : public XAssetLinker {
      public:
        using XAssetLinker::XAssetLinker;

        void Compute(BO4LinkContext& ctx, const char* id, BO4FFContext& ff) override {
            std::filesystem::path path{ ctx.linkCtx.input / id };
            std::filesystem::path stem{ path.stem() };

            BO4Json cfg{ path };
            if (!cfg.SyncConfig(false)) {
                LOG_ERROR("Can't read unlockableitem {}", path.string());
                ctx.error = true;
                return;
            }
            rapidjson::Value& root{ cfg.main };
            auto Fail = [&ctx, &path](const std::string& what) {
                LOG_ERROR("Invalid unlockableitem {}: {}", path.string(), what);
                ctx.error = true;
            };
            std::string name{ CleanName(cfg.GetString("name", stem.string().c_str())) };
            std::string nameStr{ cfg.GetString("nameStr", name.c_str()) };

            ff.data.PushStream(XFILE_BLOCK_TEMP);
            ff.data.Align(8);
            UnlockableItem* item{ ff.data.AllocStreamPtr<UnlockableItem>() };
            std::memset((void*)item, 0, sizeof(*item));

            auto Hash = [&](const char* key, XHash& out) {
                if (const rapidjson::Value* v{ Member(root, key) }; v && v->IsString() && v->GetStringLength()) {
                    out.name = ctx.HashXHash(CleanName(v->GetString()));
                }
            };
            item->name.name = ctx.HashXHash(name, true);
            Hash("displayName", item->displayName);
            Hash("displayNameShort", item->displayNameShort);
            Hash("description", item->description);
            Hash("wzDescription", item->wzDescription);
            Hash("zmDescription", item->zmDescription);
            item->globalItemIndex = (uint32_t)Integer(root, "globalItemIndex");
            item->itemIndex = (uint32_t)Integer(root, "itemIndex");
            item->scoreToUnlock = (int32_t)Integer(root, "scoreToUnlock");
            item->lowestScoreToUnlockAllowed = (int32_t)Integer(root, "lowestScoreToUnlockAllowed");
            item->unka8 = Integer(root, "unka8");
            item->unkb0 = (uint32_t)Integer(root, "unkb0");
            item->allocation = (int32_t)Integer(root, "allocation");
            item->modes = (int32_t)Integer(root, "modes");
            for (size_t i = 0; i < ACTS_ARRAYSIZE(MODE_KEYS); i++) {
                item->unkbc[i] = (int32_t)Integer(root, MODE_KEYS[i]);
            }
            item->isNullItem = Integer(root, "isNullItem");
            item->isPassive = Integer(root, "isPassive");
            item->isValid = Integer(root, "isValid", 1);
            item->isLootItem = Integer(root, "isLootItem");
            item->attributeItems = Integer(root, "attributeItems");
            item->unkd4 = (uint32_t)Integer(root, "unkd4");
            item->nameHash = (uint32_t)Integer(root, "nameHash");
            item->refHash = RefHash(nameStr);
            item->unke8 = (uint32_t)Integer(root, "unke8");
            item->unkec = (uint32_t)Integer(root, "unkec");
            item->unkf4 = (uint32_t)Integer(root, "unkf4");
            if (!EnumValue(root, "loadoutSlotIndex", loadoutSlotNames, item->loadoutSlotIndex)) {
                Fail("unknown loadoutSlotIndex");
            }
            if (!EnumValue(root, "itemGroupIndex", itemGroupNames, item->itemGroupIndex)) {
                Fail("unknown itemGroupIndex");
            }
            if (item->globalItemIndex >= MAX_GLOBAL_ITEMS) {
                Fail(std::format("globalItemIndex {} past {}", item->globalItemIndex, MAX_GLOBAL_ITEMS - 1));
            }

            ff.data.PushStream(XFILE_BLOCK_VIRTUAL);
            ff.data.AddXString(item->nameStr, nameStr.data());

            for (size_t i = 0; i < ACTS_ARRAYSIZE(IMAGE_KEYS); i++) {
                const rapidjson::Value* v{ Member(root, IMAGE_KEYS[i]) };
                if (v && v->IsString() && v->GetStringLength()) {
                    ctx.LinkAsset(XAssetType::ASSET_TYPE_IMAGE, std::format(",{}", CleanName(v->GetString())).data(), item->images[i], false, &ff);
                }
            }

            if (const rapidjson::Value* v{ Member(root, "attachments") }; v && v->IsArray() && v->Size()) {
                item->attachmentsCount = v->Size();
                item->attachments = (uint32_t*)fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(4);
                uint32_t* attachments{ ff.data.AllocStreamPtr<uint32_t>(v->Size()) };
                for (rapidjson::SizeType i = 0; i < v->Size(); i++) {
                    const char* att{ (*v)[i].IsString() ? (*v)[i].GetString() : "" };
                    auto it{ std::find_if(std::begin(attachmentsNames), std::end(attachmentsNames), [att](const char* n) { return !_strcmpi(n, att); }) };
                    if (it == std::end(attachmentsNames)) {
                        Fail(std::format("unknown attachment {}", att));
                        break;
                    }
                    attachments[i] = (uint32_t)(it - std::begin(attachmentsNames));
                }
            }

            auto Strings = [&](const char* key, uint32_t& count, ScrString_t*& out) {
                const rapidjson::Value* v{ Member(root, key) };
                if (!v || !v->IsArray() || !v->Size()) {
                    return;
                }
                count = v->Size();
                out = (ScrString_t*)fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(4);
                ScrString_t* strings{ ff.data.AllocStreamPtr<ScrString_t>(v->Size()) };
                for (rapidjson::SizeType i = 0; i < v->Size(); i++) {
                    strings[i] = (ScrString_t)ff.data.AddScrStringKeepEmpty((*v)[i].IsString() ? (*v)[i].GetString() : "");
                }
            };
            Strings("specialties", item->specialtiesCount, item->specialties);
            Strings("#hash_b7da65f4", item->stringsCount, item->strings);

            if (rapidjson::Value* bundle{ (rapidjson::Value*)Member(root, "bundle") }; bundle && bundle->IsObject()) {
                if (!scriptbundle::WriteArray(ctx, *bundle, item->bundle, ff)) {
                    Fail("bad bundle");
                }
            }
            ff.data.PopStream();
            ff.data.PopStream();
            LOG_INFO("Added asset unlockableitem {} (hash_{:x}), item {}", nameStr, item->name.name, item->globalItemIndex);
        }
    };

    class UnlockableItemTableLinker : public XAssetLinker {
      public:
        using XAssetLinker::XAssetLinker;

        void Compute(BO4LinkContext& ctx, const char* id, BO4FFContext& ff) override {
            std::filesystem::path path{ ctx.linkCtx.input / id };
            std::filesystem::path stem{ path.stem() };

            BO4Json cfg{ path };
            if (!cfg.SyncConfig(false)) {
                LOG_ERROR("Can't read unlockableitemtable {}", path.string());
                ctx.error = true;
                return;
            }
            const rapidjson::Value& root{ cfg.main };
            auto Fail = [&ctx, &path](const std::string& what) {
                LOG_ERROR("Invalid unlockableitemtable {}: {}", path.string(), what);
                ctx.error = true;
            };
            std::string name{ CleanName(cfg.GetString("name", stem.string().c_str())) };

            std::vector<std::string> list{};
            std::map<uint32_t, std::string> byIndex{};
            if (const rapidjson::Value* v{ Member(root, "elements1") }; v && v->IsArray()) {
                for (const rapidjson::Value& e : v->GetArray()) {
                    if (e.IsString()) {
                        list.push_back(CleanName(e.GetString()));
                    }
                }
            }
            const rapidjson::Value* elements2{ Member(root, "elements2") };
            if (!elements2 || !elements2->IsObject()) {
                Fail("elements2 is no object (a table dumped before the unlinker wrote it by index?)");
                return;
            }
            for (auto it{ elements2->MemberBegin() }; it != elements2->MemberEnd(); ++it) {
                char* end{};
                unsigned long idx{ std::strtoul(it->name.GetString(), &end, 10) };
                if (*end || idx >= MAX_GLOBAL_ITEMS || !it->value.IsString()) {
                    Fail(std::format("bad element {}", it->name.GetString()));
                    return;
                }
                byIndex[(uint32_t)idx] = CleanName(it->value.GetString());
            }

            // this zone's items
            size_t added{};
            if (const rapidjson::Value* v{ Member(root, "items") }; v && v->IsArray()) {
                for (const rapidjson::Value& e : v->GetArray()) {
                    std::filesystem::path itemPath{ ctx.linkCtx.input / (e.IsString() ? e.GetString() : "") };
                    BO4Json itemCfg{ itemPath };
                    if (!itemCfg.SyncConfig(false)) {
                        Fail(std::format("can't read the item {}", itemPath.string()));
                        return;
                    }
                    std::string itemName{ CleanName(itemCfg.GetString("name", itemPath.stem().string().c_str())) };
                    uint32_t idx{ (uint32_t)Integer(itemCfg.main, "globalItemIndex") };
                    if (idx >= MAX_GLOBAL_ITEMS) {
                        Fail(std::format("{}: globalItemIndex {} past {}", itemName, idx, MAX_GLOBAL_ITEMS - 1));
                        return;
                    }
                    if (!byIndex.emplace(idx, itemName).second) {
                        Fail(std::format("{}: the item {} has its globalItemIndex {}", itemName, byIndex[idx], idx));
                        return;
                    }
                    list.push_back(itemName);
                    added++;
                }
            }
            uint32_t count2{ std::max((uint32_t)Integer(root, "count2"), byIndex.empty() ? 0 : byIndex.rbegin()->first + 1) };

            ff.data.PushStream(XFILE_BLOCK_TEMP);
            ff.data.Align(8);
            UnlockableItemTable* table{ ff.data.AllocStreamPtr<UnlockableItemTable>() };
            std::memset((void*)table, 0, sizeof(*table));
            table->name.name = ctx.HashXHash(name, true);
            table->unk10 = (uint32_t)Integer(root, "unk10");
            table->unk20 = (uint32_t)Integer(root, "unk20");
            table->gadgets = (uint32_t)Integer(root, "gadgets");
            table->bubblegumpack = (uint32_t)Integer(root, "bubblegumpack");
            table->speciality = (uint32_t)Integer(root, "speciality");
            table->talisman = (uint32_t)Integer(root, "talisman");
            table->talent = (uint32_t)Integer(root, "talent");
            table->bonuscard = (uint32_t)Integer(root, "bonuscard");
            table->unk3c = (uint32_t)Integer(root, "unk3c");
            table->unk44 = (uint32_t)Integer(root, "unk44");
            table->count1 = (uint32_t)list.size();
            table->count2 = count2;

            ff.data.PushStream(XFILE_BLOCK_VIRTUAL);
            if (list.size()) {
                table->elements1 = (void**)fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(8);
                void** refs{ ff.data.AllocStreamPtr<void*>(list.size()) };
                for (size_t i = 0; i < list.size(); i++) {
                    ctx.LinkAsset(XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM, std::format(",{}", list[i]).data(), refs[i], false, &ff);
                }
            }
            if (count2) {
                table->elements2 = (void**)fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(8);
                void** refs{ ff.data.AllocStreamPtr<void*>(count2) };
                std::memset((void*)refs, 0, sizeof(*refs) * count2);
                for (auto& [idx, itemName] : byIndex) {
                    ctx.LinkAsset(XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM, std::format(",{}", itemName).data(), refs[idx], false, &ff);
                }
            }
            ff.data.PopStream();
            ff.data.PopStream();
            LOG_INFO("Added asset unlockableitemtable {} (hash_{:x}), {} items, {} of this zone", name, table->name.name, list.size(), added);
        }
    };

    utils::MapAdder<UnlockableItemLinker, XAssetType, XAssetLinker> implItem{ GetWorkers(), XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM };
    utils::MapAdder<UnlockableItemTableLinker, XAssetType, XAssetLinker> implTable{ GetWorkers(), XAssetType::ASSET_TYPE_UNLOCKABLE_ITEM_TABLE };
} // namespace
