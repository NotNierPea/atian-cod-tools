#include <includes.hpp>
#include <tools/fastfile/bo4_render_override_bundle.hpp>
#include <tools/fastfile/linkers/linker_bo4.hpp>

/*
 * Render override bundles (playrenderoverridebundle on the client), the bo4 renderoverridebundle unlinker's json as it
 * is (bo4_render_override_bundle.hpp's layout): its plain bytes as hex, its pointers apart.
 *
 * {
 *     "name": "rob_zm_bgb_eye_candy_yellow",
 *     "phases": [                                            // at most three: in, loop, out
 *         { "head": "<14 bytes>",
 *           "stages": [ { "head": "<8 bytes>", "materials": [ "#hash_x", "", "" ], "flags": "<5 bytes>",
 *                         "flags26": "0000", "constants": [ { "name": "#hash_x", "raw": "<0x20 bytes>" } ] } ],
 *           "curves": [ { "kind": 1, "pad": "<6 bytes>", "keys": [ "<0x18 bytes>", ... ] } ],
 *           "image": "#hash_x" }
 *     ]
 * }
 */
namespace {
    using namespace fastfile::linker::bo4;
    namespace rob = fastfile::bo4::rob;

    // a hex string into out (exactly len bytes), false when it isn't one
    bool ReadHex(const rapidjson::Value* v, byte* out, size_t len) {
        if (!v || !v->IsString() || v->GetStringLength() != len * 2) {
            return false;
        }
        const char* s{ v->GetString() };
        for (size_t i = 0; i < len; i++) {
            auto nib = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
            int hi{ nib(s[i * 2]) }, lo{ nib(s[i * 2 + 1]) };
            if (hi < 0 || lo < 0) {
                return false;
            }
            out[i] = (byte)(hi << 4 | lo);
        }
        return true;
    }

    const rapidjson::Value* Member(const rapidjson::Value& v, const char* name) {
        if (!v.IsObject()) {
            return nullptr;
        }
        auto it{ v.FindMember(name) };
        return it == v.MemberEnd() ? nullptr : &it->value;
    }

    // an array member's size, 0 without
    size_t Count(const rapidjson::Value* v) {
        return v && v->IsArray() ? v->Size() : 0;
    }

    class XAssetLinkerImpl : public XAssetLinker {
      public:
        using XAssetLinker::XAssetLinker;

        // an asset by name, at slot
        void Reference(BO4LinkContext& ctx, BO4FFContext& ff, XAssetType type, const rapidjson::Value* ref, void*& slot) {
            if (!ref || !ref->IsString() || !ref->GetStringLength()) {
                return;
            }
            std::string name{ ref->GetString() };
            std::string id{ std::format(",{}", name[0] == '#' ? name.substr(1) : name) };
            ctx.LinkAsset(type, id.data(), slot, false, &ff);
        }

        // a phase's arrays, what's wrong with them else an empty string
        std::string WritePhase(BO4LinkContext& ctx, BO4FFContext& ff, const rapidjson::Value& json, rob::Phase& out) {
            const rapidjson::Value* stages{ Member(json, "stages") };
            const rapidjson::Value* curves{ Member(json, "curves") };
            const size_t numStages{ Count(stages) };
            const size_t numCurves{ Count(curves) };
            if (numStages > 0xFF || numCurves > 0xFF) {
                return "at most 255 stages and curves";
            }
            if (Member(json, "head") && !ReadHex(Member(json, "head"), out.head, sizeof(out.head))) {
                return "head takes 14 bytes of hex";
            }
            out.numStages = (uint8_t)numStages;
            out.numCurves = (uint8_t)numCurves;

            if (numStages) {
                out.stages = fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(8);
                rob::Stage* st{ ff.data.AllocStreamPtr<rob::Stage>(numStages) };
                for (size_t i = 0; i < numStages; i++) {
                    const rapidjson::Value& s{ (*stages)[(rapidjson::SizeType)i] };
                    st[i] = {};
                    if (!ReadHex(Member(s, "head"), st[i].head, sizeof(st[i].head)) || !ReadHex(Member(s, "flags"), st[i].flags, sizeof(st[i].flags)) ||
                        !ReadHex(Member(s, "flags26"), st[i].flags26, sizeof(st[i].flags26))) {
                        return std::format("stage {}: head takes 8 bytes of hex, flags 5, flags26 2", i);
                    }
                    // its materials, by name
                    const rapidjson::Value* mats{ Member(s, "materials") };
                    for (size_t j = 0; j < rob::MATERIALS && j < Count(mats); j++) {
                        Reference(ctx, ff, XAssetType::ASSET_TYPE_MATERIAL, &(*mats)[(rapidjson::SizeType)j], st[i].materials[j]);
                    }
                    // its constants
                    const rapidjson::Value* consts{ Member(s, "constants") };
                    const size_t numConsts{ Count(consts) };
                    if (numConsts > 0xFF) {
                        return std::format("stage {}: at most 255 constants", i);
                    }
                    st[i].numConsts = (uint8_t)numConsts;
                    if (numConsts) {
                        st[i].constants = fastfile::linker::memory::POINTER_NEXT;
                        ff.data.Align(8);
                        byte* c{ ff.data.AllocStreamPtr<byte>(rob::CONSTANT_SIZE * numConsts) };
                        for (size_t j = 0; j < numConsts; j++) {
                            const rapidjson::Value& cv{ (*consts)[(rapidjson::SizeType)j] };
                            byte* to{ c + rob::CONSTANT_SIZE * j };
                            if (!ReadHex(Member(cv, "raw"), to, rob::CONSTANT_SIZE)) {
                                return std::format("stage {} constant {}: raw takes 32 bytes of hex", i, j);
                            }
                            // (its name: the json's, else the raw one)
                            if (const rapidjson::Value* nm{ Member(cv, "name") }; nm && nm->IsString()) {
                                *(uint64_t*)(to + 8) = ctx.HashXHash(nm->GetString(), true);
                            }
                        }
                    }
                }
            }
            if (numCurves) {
                out.curves = fastfile::linker::memory::POINTER_NEXT;
                ff.data.Align(8);
                rob::Curve* cu{ ff.data.AllocStreamPtr<rob::Curve>(numCurves) };
                for (size_t i = 0; i < numCurves; i++) {
                    const rapidjson::Value& c{ (*curves)[(rapidjson::SizeType)i] };
                    const rapidjson::Value* kind{ Member(c, "kind") };
                    const rapidjson::Value* keys{ Member(c, "keys") };
                    const size_t numKeys{ Count(keys) };
                    cu[i] = {};
                    cu[i].kind = kind && kind->IsInt() ? (uint8_t)kind->GetInt() : 1;
                    if (Member(c, "pad") && !ReadHex(Member(c, "pad"), cu[i].pad, sizeof(cu[i].pad))) {
                        return std::format("curve {}: pad takes 6 bytes of hex", i);
                    }
                    if (numKeys > 0xFF) {
                        return std::format("curve {}: at most 255 keys", i);
                    }
                    cu[i].numKeys = (uint8_t)numKeys;
                    if (numKeys) {
                        cu[i].keys = fastfile::linker::memory::POINTER_NEXT;
                        ff.data.Align(4);
                        byte* k{ ff.data.AllocStreamPtr<byte>(rob::KEY_SIZE * numKeys) };
                        for (size_t j = 0; j < numKeys; j++) {
                            if (!ReadHex(&(*keys)[(rapidjson::SizeType)j], k + rob::KEY_SIZE * j, rob::KEY_SIZE)) {
                                return std::format("curve {} key {}: takes 24 bytes of hex", i, j);
                            }
                        }
                    }
                }
            }
            Reference(ctx, ff, XAssetType::ASSET_TYPE_IMAGE, Member(json, "image"), out.image);
            return {};
        }

        void Compute(BO4LinkContext& ctx, const char* id, BO4FFContext& ff) override {
            std::filesystem::path path{ ctx.linkCtx.input / id };
            std::filesystem::path rfpath{ path.filename() };
            rfpath.replace_extension();

            BO4Json cfg{ path };
            if (!cfg.SyncConfig(false)) {
                LOG_ERROR("Can't read renderoverridebundle {}", path.string());
                ctx.error = true;
                return;
            }
            const rapidjson::Value* phases{ Member(cfg.main, "phases") };
            if (Count(phases) > rob::PHASES) {
                LOG_ERROR("renderoverridebundle {}: at most {} phases", path.string(), rob::PHASES);
                ctx.error = true;
                return;
            }

            ff.data.PushStream(XFILE_BLOCK_TEMP);
            ff.data.Align(8);
            rob::Bundle& def{ ff.data.AllocStreamRef<rob::Bundle>() };
            def = {};
            std::string assetName{ cfg.GetString("name", rfpath.string().c_str()) };
            std::string name2{ cfg.GetString("name2", "") };
            def.name[0] = ctx.HashXHash(assetName, true);
            def.name2[0] = name2.empty() || name2 == "#" ? 0 : ctx.HashXHash(name2, true);

            ff.data.PushStream(XFILE_BLOCK_VIRTUAL);
            size_t numStages{};
            for (size_t i = 0; i < Count(phases); i++) {
                const std::string why{ WritePhase(ctx, ff, (*phases)[(rapidjson::SizeType)i], def.phases[i]) };
                if (!why.empty()) {
                    LOG_ERROR("renderoverridebundle {}: phase {}: {}", path.string(), i, why);
                    ctx.error = true;
                    break;
                }
                numStages += def.phases[i].numStages;
            }
            ff.data.PopStream();
            ff.data.PopStream();
            LOG_INFO("Added asset renderoverridebundle {} (hash_{:x}), {} stages", assetName, def.name[0], numStages);
        }
    };

    utils::MapAdder<XAssetLinkerImpl, XAssetType, XAssetLinker> impl{ GetWorkers(), XAssetType::ASSET_TYPE_RENDEROVERRIDEBUNDLE };
} // namespace
