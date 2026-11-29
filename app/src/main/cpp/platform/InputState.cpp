#include "platform/InputState.h"
#include <android/input.h>

namespace vv {

bool InputState::process(const AInputEvent* event) {
    if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION) {
        return false;
    }

    const int32_t fullAction = AMotionEvent_getAction(event);
    const int32_t action = fullAction & AMOTION_EVENT_ACTION_MASK;
    const size_t pointerCount = AMotionEvent_getPointerCount(event);
    const size_t actionIndex =
        (fullAction & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
        >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

    switch (action) {
        case AMOTION_EVENT_ACTION_DOWN:
        case AMOTION_EVENT_ACTION_POINTER_DOWN:
            claim((i32)AMotionEvent_getPointerId(event, actionIndex),
                  AMotionEvent_getX(event, actionIndex),
                  AMotionEvent_getY(event, actionIndex));
            break;

        case AMOTION_EVENT_ACTION_MOVE:
            for (size_t i = 0; i < pointerCount; ++i) {
                const i32 s = slotOfId((i32)AMotionEvent_getPointerId(event, i));
                if (s >= 0) {
                    slots_[s].x = AMotionEvent_getX(event, i);
                    slots_[s].y = AMotionEvent_getY(event, i);
                }
            }
            break;

        case AMOTION_EVENT_ACTION_POINTER_UP:
            releaseId((i32)AMotionEvent_getPointerId(event, actionIndex));
            break;

        case AMOTION_EVENT_ACTION_UP:        // fim do gesto — solta todos
        case AMOTION_EVENT_ACTION_CANCEL:
            releaseAll();
            break;

        default:
            break;
    }
    return true;
}

void InputState::clearEdges() {
    for (u32 i = 0; i < kMaxPointerSlots; ++i) {
        pressed_[i] = false;
        released_[i] = false;
    }
}

i32 InputState::slotOfId(i32 id) const {
    for (u32 i = 0; i < kMaxPointerSlots; ++i) {
        if (slots_[i].down && slots_[i].id == id) {
            return (i32)i;
        }
    }
    return -1;
}

void InputState::claim(i32 id, f32 x, f32 y) {
    const i32 s = slotOfId(id);
    if (s >= 0) {   // já ativo — trata como move
        slots_[s].x = x;
        slots_[s].y = y;
        return;
    }
    for (u32 i = 0; i < kMaxPointerSlots; ++i) {
        if (!slots_[i].down) {
            slots_[i].down = true;
            slots_[i].id = id;
            slots_[i].x = x;
            slots_[i].y = y;
            pressed_[i] = true;
            return;
        }
    }
    // sem slot livre: ignora (8 toques simultâneos já é muito para a F1)
}

void InputState::releaseId(i32 id) {
    const i32 s = slotOfId(id);
    if (s < 0) {
        return;
    }
    slots_[s].down = false;
    slots_[s].id = -1;
    released_[s] = true;
}

void InputState::releaseAll() {
    for (u32 i = 0; i < kMaxPointerSlots; ++i) {
        if (slots_[i].down) {
            slots_[i].down = false;
            slots_[i].id = -1;
            released_[i] = true;
        }
    }
}

u32 InputState::activePointers() const {
    u32 n = 0;
    for (u32 i = 0; i < kMaxPointerSlots; ++i) {
        if (slots_[i].down) ++n;
    }
    return n;
}

void ViewportTouchStream::enqueue(Action action, u32 slot, f32 x, f32 y) {
    if (slot >= kMaxPointerSlots) return;
    if (pending_.size() >= 512) {
        reset();  // bounded backlog: abandon the gesture rather than lose its up
    }
    if (action == Action::Move && !pending_.empty()) {
        Event& tail = pending_.back();
        if (tail.action == Action::Move && tail.slot == slot) {
            tail.x = x;
            tail.y = y;
            return;
        }
    }
    pending_.push_back({action, slot, x, y});
}

void ViewportTouchStream::advanceFrame() {
    input_.clearEdges();
    u32 moved = 0;
    u32 cancelled = 0;
    while (!pending_.empty()) {
        const auto [action, slot, x, y] = pending_.front();
        const u32 bit = 1u << slot;
        if (action == Action::Cancel) {
            input_.injectCancel(slot);
            cancelled |= bit;
        } else {
            if ((cancelled & bit) || input_.pressed(slot) ||
                input_.released(slot)) break;
            if (action == Action::Down) {
                if (!input_.down(slot)) input_.injectDown(slot, x, y);
            } else if (input_.down(slot)) {
                if (action == Action::Move) {
                    input_.injectMove(slot, x, y);
                    moved |= bit;
                } else {
                    f32 lastX, lastY;
                    input_.pos(slot, lastX, lastY);
                    if (x != lastX || y != lastY) {
                        input_.injectMove(slot, x, y);
                        moved |= bit;
                    }
                    if (moved & bit) break; // let orbit/gizmo consume final delta
                    input_.injectUp(slot);
                }
            }
        }
        pending_.pop_front();
    }
}

void ViewportTouchStream::reset() {
    pending_.clear();
    input_.resetAll();
}

} // namespace vv
