#pragma once
#include <cstddef>
#include <cstdint>

/*
 * Render override bundles, what the client scripts draw over an entity (playrenderoverridebundle). From the retail
 * loader (sub_142E29420, its phases sub_142E28D90), the postfx bundle's sibling:
 *
 * the bundle 0x98: its name and another (XHash 0x00, 0x10), its three phases (0x20: in, loop, out), 0x28 each: plain
 * bytes (0x00), its stage count (u8 0x0E) and curve count (u8 0x0F), its stages (0x10), its curves (0x18), an image
 * (0x20);
 * a stage 0x30: plain bytes (0x00), three materials (0x08), plain bytes (0x20), its constant count (u8 0x25), its
 * constants (0x28);
 * a constant 0x20: its name (XHash 0x08: the material's constant it drives), its curves and channels (0x18..);
 * a curve 0x10: a kind (u8 0x00), its key count (u8 0x01), its keys (0x08), each key 0x18.
 *
 * In the zone: the bundle, then (virtual) each phase: its stages, each stage's materials and constants, its curves,
 * each curve's keys, its image.
 */
namespace fastfile::bo4::rob {
    constexpr size_t PHASES{ 3 };
    constexpr size_t MATERIALS{ 3 };
    constexpr size_t CONSTANT_SIZE{ 0x20 };
    constexpr size_t KEY_SIZE{ 0x18 };

    struct Curve {
        uint8_t kind;
        uint8_t numKeys;
        uint8_t pad[6];
        uintptr_t keys;
    };
    static_assert(sizeof(Curve) == 0x10);

    struct Stage {
        uint8_t head[8];
        void* materials[MATERIALS];
        uint8_t flags[5];
        uint8_t numConsts;
        uint8_t flags26[2];
        uintptr_t constants;
    };
    static_assert(sizeof(Stage) == 0x30);

    struct Phase {
        uint8_t head[0xE];
        uint8_t numStages;
        uint8_t numCurves;
        uintptr_t stages;
        uintptr_t curves;
        void* image;
    };
    static_assert(sizeof(Phase) == 0x28);

    struct Bundle {
        uint64_t name[2];
        uint64_t name2[2];
        Phase phases[PHASES];
    };
    static_assert(sizeof(Bundle) == 0x98);
} // namespace fastfile::bo4::rob
