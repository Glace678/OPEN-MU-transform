#pragma once

#include <cstddef>

// Builds the order particle draws are submitted in.
//
// Particles are stored in a fixed slot array and were historically drawn in slot order,
// which is allocation order -- textures interleave, so the ImmediateRenderer's batch
// (GLP-19) breaks on nearly every sprite and each one becomes its own draw call. Grouping
// consecutive draws by texture lets those batches actually merge.
//
// Reordering draws is only sound where the pixels cannot depend on the order, so this
// never reorders freely: the caller classifies each particle, and only particles marked
// reorderable are grouped, and only within a stretch that contains no barrier. Everything
// else keeps its original relative position.
namespace Render::Effects::DrawOrder
{
// One particle's place in the submission order, as classified by the caller.
struct Entry
{
    // Index into the caller's particle array. Carried through untouched -- some draw
    // cases derive their look from the slot, so it must stay bound to the particle.
    int particleIndex;

    // Texture this particle binds. Particles that share it can merge into one batch,
    // so it is what reorderable stretches get grouped by.
    int textureKey;

    // False for anything whose pixels could change if it moved relative to its
    // neighbours: a non-additive blend mode (additive accumulation is commutative,
    // alpha blending and alpha testing are not), a draw case that switches blend
    // mode for itself, a draw case that binds multiple textures, or a case that
    // toggles the sticky depth-test state and so changes how every particle after
    // it is drawn.
    bool reorderable;
};

// Returns true when RenderParticle() overrides the additive default blend mode for
// (type, subType), making the draw non-commutative and therefore a barrier.
// Kept in sync with every blend-state call in RenderParticle() in ZzzEffectParticle.cpp.
bool DrawCaseOverridesBlend(int type, int subType);

// Returns true when RenderParticle() binds more than one texture for type (currently
// BITMAP_SHINY + 6, which draws o->TexType and BITMAP_LIGHT), so grouping it into a
// single-texture stretch would inject a mid-batch texture switch.
bool DrawCaseBindsMultipleTextures(int type);

// Reorders entries in place: each maximal stretch of reorderable entries is grouped by
// textureKey, and non-reorderable entries stay exactly where they are, acting as
// barriers that no draw may cross. Within each texture group, entries are ordered by
// ascending particleIndex (slot-index order), which matches input order when entries
// arrive in strictly ascending particleIndex order from ActiveSlots::Visit.
//
// With every entry non-reorderable this is a no-op, which is what makes the classifier
// free to be as conservative as it likes.
void GroupByTexture(Entry* entries, size_t count);
}
