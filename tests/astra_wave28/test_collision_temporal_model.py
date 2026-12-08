"""Authored finite-bit examples, NOT a game oracle or a native-code test.

No game files, addresses, tile tables, emulation, or reference library required.
The event stream explicitly supplies collision operations; changing metadata
does not imply a collision write. This models the ambiguity, not its routing.
"""

from dataclasses import dataclass, replace
from itertools import permutations
import unittest


@dataclass(frozen=True)
class Contributor:
    name: str
    cells: tuple[int, ...]
    mask: int
    extra: int = 0


def final_union(contributors, size):
    """Fresh allocation followed by OR of all effective final contributors."""
    grid = [0] * size
    for item in contributors:
        for cell in item.cells:
            grid[cell] |= item.mask | item.extra
    return grid


def temporal(events, size):
    """Explicit authored writes, with retained records separate from grid bits.

    A clear destructively removes the supplied bits even if another record
    describes them. An extra-bit application must be an explicit stamp event.
    No claim is made about which game paths emit any of these events.
    """
    grid = [0] * size
    records = {}
    for operation, item in events:
        if operation not in ("stamp", "clear", "metadata"):
            raise ValueError(operation)
        if operation != "clear":
            records[item.name] = item
        if operation == "metadata":
            continue
        for cell in item.cells:
            if operation == "stamp":
                grid[cell] |= item.mask | item.extra
            else:
                grid[cell] &= ~(item.mask | item.extra)
    return grid, records


class TemporalCollisionExamples(unittest.TestCase):
    def setUp(self):
        # Deliberately tiny invented geometry and masks, not captured tile data.
        self.a = Contributor("retained", (0, 1), 0b0011)
        self.b = Contributor("replaced", (1, 2), 0b0011)
        self.zero = replace(self.b, mask=0)

    def test_initial_union_matches_stamps(self):
        grid, _ = temporal([("stamp", self.a), ("stamp", self.b)], 3)
        self.assertEqual(grid, [3, 3, 3])
        self.assertEqual(grid, final_union([self.a, self.b], 3))

    def test_clear_restamp_erases_shared_bits_only_in_footprint(self):
        grid, records = temporal([
            ("stamp", self.a), ("stamp", self.b),
            ("clear", self.b), ("stamp", self.zero),
        ], 3)
        self.assertEqual(grid, [3, 0, 0])
        self.assertEqual(records[self.a.name], self.a)
        self.assertEqual(final_union(records.values(), 3), [3, 3, 0])

    def test_same_final_records_do_not_determine_live_buffer(self):
        early, early_records = temporal([
            ("stamp", self.a), ("stamp", self.b),
            ("clear", self.b), ("stamp", self.zero),
        ], 3)
        late, late_records = temporal([
            ("stamp", self.b), ("clear", self.b),
            ("stamp", self.zero), ("stamp", self.a),
        ], 3)
        self.assertEqual(early_records, late_records)
        self.assertEqual(early, [3, 0, 0])
        self.assertEqual(late, [3, 3, 0])

    def test_metadata_extra_is_not_a_collision_write(self):
        flagged = replace(self.zero, extra=0b1000)
        grid, records = temporal([
            ("stamp", self.b), ("clear", self.b),
            ("stamp", self.zero), ("metadata", flagged),
        ], 3)
        self.assertEqual(grid, [0, 0, 0])
        self.assertEqual(final_union(records.values(), 3), [0, 8, 8])

    def test_explicit_extra_stamp_changes_buffer(self):
        flagged = replace(self.zero, extra=0b1000)
        grid, _ = temporal([("metadata", flagged), ("stamp", flagged)], 3)
        self.assertEqual(grid, [0, 8, 8])

    def test_rebuild_is_an_observable_operation(self):
        grid, records = temporal([
            ("stamp", self.a), ("stamp", self.b),
            ("clear", self.b), ("stamp", self.zero),
        ], 3)
        rebuilt = final_union(records.values(), 3)
        self.assertEqual(grid, [3, 0, 0])
        self.assertEqual(rebuilt, [3, 3, 0])

    def test_disjoint_bits_survive_clear(self):
        a = replace(self.a, mask=0b1000)
        grid, records = temporal([
            ("stamp", a), ("stamp", self.b),
            ("clear", self.b), ("stamp", self.zero),
        ], 3)
        self.assertEqual(grid, [8, 8, 0])
        self.assertEqual(grid, final_union(records.values(), 3))

    def test_partial_bit_overlap_preserves_unrelated_bits(self):
        a = replace(self.a, mask=0b1010)
        grid, _ = temporal([
            ("stamp", a), ("stamp", self.b), ("clear", self.b),
        ], 3)
        self.assertEqual(grid, [10, 8, 0])

    def test_final_union_is_order_independent(self):
        for items in permutations([self.a, self.zero, replace(self.zero, extra=8)]):
            self.assertEqual(final_union(items, 3), [3, 11, 8])

    def test_all_four_bit_masks_characterize_lost_shared_bits(self):
        # Exhaust all authored A/old-B/new-B triples; lost bits are exactly
        # shared old bits not restored by the replacement, in this one cell.
        for a in range(16):
            for old in range(16):
                for new in range(16):
                    retained = Contributor("a", (0,), a)
                    before = Contributor("b", (0,), old)
                    after = replace(before, mask=new)
                    grid, records = temporal([
                        ("stamp", retained), ("stamp", before),
                        ("clear", before), ("stamp", after),
                    ], 1)
                    rebuilt = final_union(records.values(), 1)[0]
                    self.assertEqual(rebuilt ^ grid[0], a & old & ~new)
                    self.assertEqual(grid[0] & ~rebuilt, 0)

    def test_reference_counted_removal_is_a_different_contract(self):
        # Rebuilding retained contributors also represents per-bit ownership
        # counting here. It deliberately disagrees with destructive removal.
        grid, records = temporal([
            ("stamp", self.a), ("stamp", self.b),
            ("clear", self.b), ("stamp", self.zero),
        ], 3)
        self.assertNotEqual(grid, final_union(records.values(), 3))

    def test_unknown_event_rejected(self):
        with self.assertRaises(ValueError):
            temporal([("implicit-rebuild", self.a)], 3)


if __name__ == "__main__":
    unittest.main()
