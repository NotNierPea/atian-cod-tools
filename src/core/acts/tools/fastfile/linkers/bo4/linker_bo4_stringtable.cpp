#include <includes.hpp>
#include <rapidcsv.h>
#include <numeric>
#include <tools/fastfile/linkers/linker_bo4.hpp>

namespace {
    using namespace fastfile::linker::bo4;

    union StringTableCellValue {
        XHash hash;
        const char* string_value;
        int64_t int_value;
        float float_value;
        byte bool_value;
    };

    enum StringTableCellType : byte {
        STC_TYPE_UNDEFINED = 0,
        STC_TYPE_STRING = 1,
        STC_TYPE_HASHED2 = 2,
        STC_TYPE_INT = 4,
        STC_TYPE_FLOAT = 5,
        STC_TYPE_BOOL = 6,
        STC_TYPE_HASHED7 = 7,
        STC_TYPE_HASHED8 = 8,
    };

    struct StringTableCell {
        const char* string;
        const char* hash;
    };
    static_assert(sizeof(StringTableCell) == 0x10);

    struct StringTableVar {
        StringTableCellValue value{};
        uint32_t pad10{};
        StringTableCellType type{};
    };
    static_assert(sizeof(StringTableVar) == 0x18);

    struct StringTable {
        XHash name;
        int columnCount;
        int rowCount;
        int cellcount;
        int unk38_count;
        StringTableCell* cells;
        StringTableVar* values;
        uint16_t* unk30;
        XHash* unk38;
    };
    static_assert(sizeof(StringTable) == 0x40);

    // the index holds cell numbers as int16
    constexpr size_t MAX_INDEXED_CELLS = 0x7FFF;

    uint32_t TextHash(const char* text) {
        uint32_t h{ 0x1505 };
        for (const char* c{ text }; *c; c++) {
            h = h * 0x21 + (uint32_t)std::tolower((unsigned char)*c);
        }
        return h;
    }

    // the hash of a cell the index is sorted by, as the game makes it (sub_1428A3750)
    uint32_t CellHash(const StringTableVar& var, const std::string& text) {
        switch (var.type) {
        case STC_TYPE_STRING:
            return TextHash(text.data());
        case STC_TYPE_HASHED2:
        case STC_TYPE_HASHED7:
        case STC_TYPE_HASHED8:
            return (uint32_t)var.value.hash.name;
        case STC_TYPE_INT:
            return TextHash(std::to_string(var.value.int_value).data());
        case STC_TYPE_FLOAT:
            return TextHash(utils::va("%f", var.value.float_value));
        case STC_TYPE_BOOL:
            return TextHash(var.value.bool_value ? "true" : "false");
        default:
            return 0;
        }
    }

    class XAssetLinkerImpl : public XAssetLinker {
      public:
        using XAssetLinker::XAssetLinker;

        void Compute(BO4LinkContext& ctx, const char* id, BO4FFContext& ff) override {
            std::filesystem::path rfpath{ id };
            std::filesystem::path path{ ctx.linkCtx.input / rfpath };
            utils::InFileCE is{ path };
            if (!is) {
                LOG_ERROR("Can't read {}", path.string());
                ctx.error = true;
                return;
            }

            rapidcsv::Document doc{};

            doc.Load(is, rapidcsv::LabelParams(-1, -1), rapidcsv::SeparatorParams(','));

            ff.data.PushStream(XFILE_BLOCK_TEMP);
            StringTable& table{ ff.data.AllocStreamRef<StringTable>() };
            table.name.name = ctx.HashPathName(rfpath);
            table.columnCount = (int32_t)doc.GetColumnCount();
            table.rowCount = doc.GetRowCount() ? (int32_t)(doc.GetRowCount() - 1) : 0;
            table.values = (StringTableVar*)fastfile::linker::memory::POINTER_NEXT;

            if (table.rowCount) {
                std::unique_ptr<StringTableCellType[]> types{
                    std::make_unique<StringTableCellType[]>(table.columnCount)
                };

                // load the type header
                for (size_t i = 0; i < table.columnCount; i++) {
                    const std::string type{ doc.GetCell<std::string>(i, 0) };

                    switch (hash::Hash64(type)) {
                    case hash::Hash64("UNDEFINED"):
                        types[i] = STC_TYPE_UNDEFINED;
                        break;
                    case hash::Hash64("STRING"):
                        types[i] = STC_TYPE_STRING;
                        break;
                    case hash::Hash64("HASH"):
                    case hash::Hash64("HASH2"):
                        types[i] = STC_TYPE_HASHED2;
                        break;
                    case hash::Hash64("INT"):
                        types[i] = STC_TYPE_INT;
                        break;
                    case hash::Hash64("FLOAT"):
                        types[i] = STC_TYPE_FLOAT;
                        break;
                    case hash::Hash64("BOOL"):
                        types[i] = STC_TYPE_BOOL;
                        break;
                    case hash::Hash64("HASH7"):
                        types[i] = STC_TYPE_HASHED7;
                        break;
                    case hash::Hash64("HASH8"):
                        types[i] = STC_TYPE_HASHED8;
                        break;
                    default:
                        LOG_ERROR("Can't compile string table type {}", type);
                        return;
                    }
                }

                // load the values
                ff.data.PushStream(XFILE_BLOCK_VIRTUAL);
                // the game aligns the values to 8, a table after strings would shift every later offset
                ff.data.Align(8);
                StringTableVar* vars{ ff.data.AllocStreamPtr<StringTableVar>(table.rowCount * table.columnCount) };
                for (size_t i = 1; i <= table.rowCount; i++) {
                    for (size_t j = 0; j < table.columnCount; j++) {
                        const std::string val{ doc.GetCell<std::string>(j, i) };
                        StringTableVar& var{ vars[(i - 1) * table.columnCount + j] };
                        var.type = types[j];

                        switch (var.type) {
                        case STC_TYPE_UNDEFINED:
                            // nothing to do
                            break;
                        case STC_TYPE_STRING:
                            var.value.string_value = (const char*)fastfile::linker::memory::POINTER_NEXT;
                            ff.data.WriteStream(val);
                            break;
                        case STC_TYPE_HASHED2:
                        case STC_TYPE_HASHED7:
                        case STC_TYPE_HASHED8:
                            var.value.hash.name = ctx.HashXHash(val.data());
                            break;
                        case STC_TYPE_INT:
                            var.value.int_value = utils::ParseFormatInt(val.data());
                            break;
                        case STC_TYPE_FLOAT:
                            var.value.float_value = std::strtof(val.data(), nullptr);
                            break;
                        case STC_TYPE_BOOL:
                            var.value.bool_value = utils::EqualIgnoreCase("true", val);
                            break;
                        default:
                            throw std::runtime_error("STRINGTABLE LINKER MISSING CASE");
                        }
                        var.pad10 = CellHash(var, val);
                    }
                }

                // the cells by their hash, what a lookup searches (sub_1428A33F0): without it only rows can be read
                size_t cellCount{ (size_t)table.rowCount * table.columnCount };
                if (cellCount <= MAX_INDEXED_CELLS) {
                    std::vector<uint16_t> index(cellCount);
                    std::iota(index.begin(), index.end(), (uint16_t)0);
                    std::stable_sort(index.begin(), index.end(), [vars](uint16_t a, uint16_t b) { return vars[a].pad10 < vars[b].pad10; });
                    table.unk30 = (uint16_t*)fastfile::linker::memory::POINTER_NEXT;
                    ff.data.Align(2);
                    uint16_t* out{ ff.data.AllocStreamPtr<uint16_t>(cellCount) };
                    std::memcpy(out, index.data(), cellCount * sizeof(*out));
                } else {
                    LOG_WARNING("stringtable {}: {} cells, too many for an index: no lookup will find them", rfpath.string(), cellCount);
                }
                ff.data.PopStream();
            }

            ff.data.PopStream();

            LOG_INFO("Added asset stringtable {} (hash_{:x})", rfpath.string(), table.name.name);
        }
    };

    utils::MapAdder<XAssetLinkerImpl, XAssetType, XAssetLinker> impl{ GetWorkers(),
                                                                      XAssetType::ASSET_TYPE_STRINGTABLE };
} // namespace