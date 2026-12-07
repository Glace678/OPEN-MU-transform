// Purpose: own the focused action of the top modal without retaining widget pointers.
// Entry points: Begin, Add, Finish, PreferredContact and Forget.
// Collaborators: FocusNavigator, the modal manager, and visible message-box buttons.
// Invariant: a destroyed owner cannot leave a navigable node or a queued contact target.
#pragma once

#include "Core/Input/FocusNavigator.h"
#include "UI/NewUI/Dialogs/MessageBoxLayoutSpec.h"

namespace UI::Dialogs
{
class ModalActionFocus
{
public:
    void Begin(const void* owner)
    {
        drawing_ = owner;
        cancel_.reset();
        owner_ = owner;
        nextId_ = 1;
        Core::Input::FocusNavigator::Instance().BeginFrame();
    }

    void Add(DialogRect rect, bool enabled, bool cancel)
    {
        if (!drawing_)
            return;
        if (cancel && enabled)
            cancel_ = rect;
        const auto id = nextId_++;
        Core::Input::FocusNavigator::Instance().Register(
            drawing_, id, rect.x, rect.y, rect.width, rect.height, enabled);
    }

    void Finish(float pointerX, float pointerY)
    {
        auto& focus = Core::Input::FocusNavigator::Instance();
        focus.EndFrame(pointerX, pointerY);
        preferred_ = focus.Current();
        drawing_ = nullptr;
    }

    std::optional<DialogRect> PreferredContact(const void* owner) const
    {
        if (owner != owner_ || !owner_)
            return std::nullopt;
        auto node = Core::Input::FocusNavigator::Instance().Current();
        if (!node || node->owner != reinterpret_cast<std::uintptr_t>(owner))
            node = preferred_;
        if (node)
            return DialogRect{node->x, node->y, node->width, node->height};
        return std::nullopt;
    }

    std::optional<DialogRect> CancelContact(const void* owner) const
    {
        return owner && owner == owner_ ? cancel_ : std::nullopt;
    }

    void Forget(const void* owner)
    {
        if (owner != owner_ || !owner_)
            return;
        Core::Input::FocusNavigator::Instance().Clear();
        preferred_.reset();
        cancel_.reset();
        nextId_ = 1;
        drawing_ = owner_ = nullptr;
    }
private:
    std::optional<DialogRect> cancel_;
    std::uint32_t nextId_{1};
    const void* drawing_{};
    const void* owner_{};
    std::optional<Core::Input::FocusNode> preferred_;
};
} // namespace UI::Dialogs
