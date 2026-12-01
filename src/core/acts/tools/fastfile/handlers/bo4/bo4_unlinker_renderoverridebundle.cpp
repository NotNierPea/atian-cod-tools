#include <includes.hpp>
#include <tools/fastfile/bo4_render_override_bundle.hpp>
#include <tools/fastfile/handlers/handler_game_bo4.hpp>

/*
 * Render override bundles (bo4_render_override_bundle.hpp's layout). The json is the linker's
 * (linker_bo4_renderoverridebundle.cpp): the plain bytes as hex, its pointers apart.
 */
namespace {
    using namespace fastfile::handlers::bo4;
    namespace rob = fastfile::bo4::rob;

    std::string Hex(const void* ptr, size_t len) {
        std::string out{};
        for (size_t i = 0; i < len; i++) {
            out += std::format("{:02x}", ((const byte*)ptr)[i]);
        }
        return out;
    }

    class ImplWorker : public Worker {
        using Worker::Worker;

        void WriteStage(BO4JsonWriter& json, const rob::Stage& s) {
            json.BeginObject();
            json.WriteFieldValueString("head", Hex(s.head, sizeof(s.head)));
            json.WriteFieldNameString("materials");
            json.BeginArray();
            for (void* mat : s.materials) {
                json.WriteValueXAsset(games::bo4::pool::ASSET_TYPE_MATERIAL, mat);
            }
            json.EndArray();
            json.WriteFieldValueString("flags", Hex(s.flags, sizeof(s.flags)));
            json.WriteFieldValueString("flags26", Hex(s.flags26, sizeof(s.flags26)));
            json.WriteFieldNameString("constants");
            json.BeginArray();
            for (size_t j = 0; s.constants && j < s.numConsts; j++) {
                byte* c{ (byte*)s.constants + rob::CONSTANT_SIZE * j };
                json.BeginObject();
                json.WriteFieldValueXHash("name", *(XHash*)(c + 8));
                json.WriteFieldValueString("raw", Hex(c, rob::CONSTANT_SIZE));
                json.EndObject();
            }
            json.EndArray();
            json.EndObject();
        }

        void WriteCurve(BO4JsonWriter& json, const rob::Curve& c) {
            json.BeginObject();
            json.WriteFieldValueNumber("kind", c.kind);
            json.WriteFieldValueString("pad", Hex(c.pad, sizeof(c.pad)));
            if (c.keys) {
                json.WriteFieldNameString("keys");
                json.BeginArray();
                for (size_t j = 0; j < c.numKeys; j++) {
                    json.WriteValueString(Hex((byte*)c.keys + rob::KEY_SIZE * j, rob::KEY_SIZE));
                }
                json.EndArray();
            }
            json.EndObject();
        }

        void Unlink(fastfile::FastFileOption& opt, void* ptr) {
            rob::Bundle* asset{ (rob::Bundle*)ptr };
            XHash& name{ *(XHash*)asset->name };

            std::filesystem::path outFile{ opt.m_output / "bo4" / "source" / "tables" / "renderoverridebundle" /
                                           fastfile::GetCurrentContext().ffname /
                                           std::format("{}.json", hashutils::ExtractTmp("file", name)) };
            std::filesystem::create_directories(outFile.parent_path());
            BO4JsonWriter json{};
            size_t numStages{};

            json.BeginObject();
            json.WriteFieldValueXHash("name", name);
            json.WriteFieldValueXHash("name2", *(XHash*)asset->name2);
            json.WriteFieldNameString("phases");
            json.BeginArray();
            for (rob::Phase& p : asset->phases) {
                json.BeginObject();
                json.WriteFieldValueString("head", Hex(p.head, sizeof(p.head)));
                json.WriteFieldNameString("stages");
                json.BeginArray();
                for (size_t i = 0; p.stages && i < p.numStages; i++) {
                    WriteStage(json, ((rob::Stage*)p.stages)[i]);
                    numStages++;
                }
                json.EndArray();
                json.WriteFieldNameString("curves");
                json.BeginArray();
                for (size_t i = 0; p.curves && i < p.numCurves; i++) {
                    WriteCurve(json, ((rob::Curve*)p.curves)[i]);
                }
                json.EndArray();
                if (p.image) {
                    json.WriteFieldValueXAsset("image", games::bo4::pool::ASSET_TYPE_IMAGE, p.image);
                }
                json.EndObject();
            }
            json.EndArray();
            json.EndObject();

            LOG_OPT_INFO("Dump renderoverridebundle {} ({} stages)", outFile.string(), numStages);
            if (!json.WriteToFile(outFile)) {
                LOG_ERROR("Error when dumping {}", outFile.string());
            }
        }
    };

    utils::MapAdder<ImplWorker, games::bo4::pool::XAssetType, Worker> impl{
        GetWorkers(), games::bo4::pool::XAssetType::ASSET_TYPE_RENDEROVERRIDEBUNDLE
    };
} // namespace
