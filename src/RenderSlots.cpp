module fungl:render_slots;

import std;

namespace fungl::detail
{
    // Positions in the dense array can change independently of IDs and painter order.
    // RenderList::State stores this partition's type by value.
    // NOLINTNEXTLINE(misc-use-internal-linkage)
    class RenderSlots
    {
    public:
        static constexpr auto End = std::numeric_limits<std::size_t>::max();

        struct Allocation
        {
            std::size_t slot;
            std::uint64_t id;
        };

        [[nodiscard]] auto find(std::uint64_t id) const noexcept -> std::size_t
        {
            const auto index = static_cast<std::size_t>(id & SlotMask);

            if ((id & Indirect) != 0)
            {
                const auto found = indirect_.find(id);
                return found == std::end(indirect_) ? End : slots_.at(found->second).position;
            }

            if (id == 0 || index >= std::size(slots_))
            {
                return End;
            }

            const auto& slot = slots_.at(index);
            return slot.id == id ? slot.position : End;
        }

        [[nodiscard]] auto append(std::size_t position) -> Allocation
        {
            if (free_ == End)
            {
                slots_.emplace_back();
                free_ = std::size(slots_) - 1;
            }

            const auto index = free_;
            const auto id = issue(index);
            auto& slot = slots_.at(index);
            free_ = slot.position;
            slot = {.id = id, .position = position};
            link(index, End);
            return {.slot = index, .id = id};
        }

        auto remove(std::size_t index) noexcept -> void
        {
            unlink(index);
            auto& slot = slots_.at(index);

            if ((slot.id & Indirect) != 0)
            {
                indirect_.erase(slot.id);
            }

            slot = {.position = free_};
            free_ = index;
            // Every slot reused after this removal needs a newer token. Slots
            // removed together can share the next token because their indices differ.
            token_ = 0;
        }

        auto relocate(std::size_t index, std::size_t position) noexcept -> void
        {
            slots_.at(index).position = position;
        }

        [[nodiscard]] auto moveBefore(std::size_t index, std::size_t before) noexcept -> bool
        {
            if (index == before || slots_.at(index).next == before)
            {
                return false;
            }

            unlink(index);
            link(index, before);
            return true;
        }

        auto inOrder(const auto& visit) const -> void
        {
            for (auto index = head_; index != End; index = slots_.at(index).next)
            {
                visit(slots_.at(index).position);
            }
        }

    private:
        struct Slot
        {
            std::uint64_t id{};
            std::size_t position{End}; // Next free slot while vacant.
            std::size_t previous{End};
            std::size_t next{End};
        };

        static constexpr auto SlotBits = std::numeric_limits<std::uint32_t>::digits;
        static constexpr auto SlotMask = (std::uint64_t{1} << SlotBits) - 1;
        static constexpr auto Indirect = std::uint64_t{1} << (std::numeric_limits<std::uint64_t>::digits - 1);
        static constexpr auto MaxToken = (Indirect - 1) >> SlotBits;

        // Fresh slots in a list share a token. The issuer is common to every list,
        // including lists created after clear() or a move.
        [[nodiscard]] static auto nextToken() -> std::uint64_t
        {
            static std::atomic<std::uint64_t> next{1};
            auto token = next.load(std::memory_order_relaxed);

            while (token < Indirect)
            {
                if (next.compare_exchange_weak(token, token + 1, std::memory_order_relaxed))
                {
                    return token;
                }
            }

            throw std::length_error{"Render ID space exhausted"};
        }

        [[nodiscard]] auto issue(std::size_t index) -> std::uint64_t
        {
            if (token_ == 0)
            {
                token_ = nextToken();
            }

            if (index <= SlotMask && token_ <= MaxToken)
            {
                return (token_ << SlotBits) | index;
            }

            // Neither field may wrap. The high half of the ID space is table-backed.
            const auto id = Indirect | std::exchange(token_, 0);
            indirect_.emplace(id, index);
            return id;
        }

        auto link(std::size_t index, std::size_t before) noexcept -> void
        {
            auto& slot = slots_.at(index);
            auto& previous = before == End ? tail_ : slots_.at(before).previous;
            slot.previous = previous;
            slot.next = before;
            (previous == End ? head_ : slots_.at(previous).next) = index;
            previous = index;
        }

        auto unlink(std::size_t index) noexcept -> void
        {
            const auto& slot = slots_.at(index);
            (slot.previous == End ? head_ : slots_.at(slot.previous).next) = slot.next;
            (slot.next == End ? tail_ : slots_.at(slot.next).previous) = slot.previous;
        }

        std::vector<Slot> slots_;
        std::size_t head_{End};
        std::size_t tail_{End};
        std::size_t free_{End};
        std::uint64_t token_{};
        std::unordered_map<std::uint64_t, std::size_t> indirect_;
    };
}
