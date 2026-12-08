/* ###
 * Added to Ghidra 12.1.4's PDB feature (package ghidra.app.util.bin.format.pdb) by
 * tools/ghidra/patches/apply.sh; Ghidra is licensed under the Apache License, Version 2.0.
 */
package ghidra.app.util.bin.format.pdb;

import java.util.*;

import ghidra.program.model.data.*;

/**
 * DefaultCompositeMember.removeUnnecessaryPadding, linear.
 * <p>
 * Ghidra's version tests each explicit padding member of a packed structure by deleting it, repacking the whole
 * structure, comparing the next member's offset and the length, and re-inserting it (another full repack) if anything
 * moved: O(paddings x members) repacks' worth of work, which never finished on the Xbox One MW2019 PDB's largest
 * structures. Here each padding is tested in a scratch structure of three members (a filler up to the previous kept
 * member's offset, that member, the next member): a packed member's placement depends only on what precedes it, so
 * this places the next member exactly where the real repack would. The paddings that pass are deleted in one call.
 * The cases this reasoning does not cover use Ghidra's own test for that padding ({@link #removeSlow}'s step): a
 * bit-field on either side, a zero-length member, the previous member not where the scratch puts it, the last
 * padding (the structure's length decides it). Afterwards every remaining member's offset and the length are checked
 * against the original; on any difference the structure is restored and Ghidra's algorithm runs instead.
 */
public final class PaddingRemoval {

	static final String PADDING_COMPONENT_NAME = "_padding_";

	private PaddingRemoval() {
	}

	static boolean isPadding(DataTypeComponent dtc) {
		return !dtc.isBitFieldComponent() && PADDING_COMPONENT_NAME.equals(dtc.getFieldName());
	}

	/** Ghidra 12.1.4's DefaultCompositeMember.removeUnnecessaryPadding, unchanged (the reference). */
	public static void removeSlow(Structure struct) {
		int preferredLength = struct.getLength();
		DataTypeComponent[] definedComponents = struct.getDefinedComponents();
		int lastIndex = definedComponents.length - 1;
		for (int i = 0; i < definedComponents.length; i++) {
			DataTypeComponent dtc = definedComponents[i];
			if (!isPadding(dtc)) {
				continue; // leave bitfield padding intact
			}
			int nextComponentOffset = -1;
			if (i < lastIndex) {
				nextComponentOffset = definedComponents[i + 1].getOffset();
			}
			int ordinal = dtc.getOrdinal();
			struct.delete(ordinal);
			if (struct.getLength() != preferredLength || (nextComponentOffset > 0 &&
				nextComponentOffset != definedComponents[i + 1].getOffset())) {
				struct.insert(ordinal, dtc.getDataType(), -1, PADDING_COMPONENT_NAME, null);
			}
		}
	}

	/** The same result as {@link #removeSlow}, in time linear in the number of members. */
	public static void remove(Structure struct, DataTypeManager dtm) {
		int preferredLength = struct.getLength();
		DataTypeComponent[] defined = struct.getDefinedComponents();
		int n = defined.length;
		int[] offsets = new int[n];
		for (int i = 0; i < n; i++) {
			offsets[i] = defined[i].getOffset();
		}
		Structure original = (Structure) struct.copy(dtm);

		Set<Integer> removable = new HashSet<>();
		int lastKept = -1; // index of the last member that stays, before the current one
		for (int i = 0; i < n; i++) {
			DataTypeComponent dtc = defined[i];
			if (!isPadding(dtc)) {
				lastKept = i;
				continue;
			}
			Boolean ok = (i < n - 1) ? fitsWithout(struct, dtm, defined, lastKept, i + 1) : null;
			if (ok == null && i > 0 && removable.contains(defined[i - 1].getOrdinal())) {
				// two paddings in a row, the first one going: the real test needs it gone first; rare enough to
				// hand the whole structure to Ghidra's algorithm
				removeSlow(struct);
				return;
			}
			if (ok == null) {
				// Ghidra's own test on the real structure, for this padding alone (earlier removals are not yet
				// applied, but they moved nothing and the member before this one stays, so the outcome is the same)
				int ordinal = dtc.getOrdinal();
				int nextOffset = i < n - 1 ? defined[i + 1].getOffset() : -1;
				struct.delete(ordinal);
				ok = struct.getLength() == preferredLength &&
					!(nextOffset > 0 && nextOffset != defined[i + 1].getOffset());
				struct.insert(ordinal, dtc.getDataType(), -1, PADDING_COMPONENT_NAME, null);
				defined = struct.getDefinedComponents(); // the re-inserted padding is a new component
			}
			if (ok) {
				removable.add(defined[i].getOrdinal());
			}
			else {
				lastKept = i;
			}
		}
		if (removable.isEmpty()) {
			return;
		}
		struct.delete(removable);

		// verify: every other member where it was, the same length
		boolean same = struct.getLength() == preferredLength;
		int k = 0;
		DataTypeComponent[] after = struct.getDefinedComponents();
		for (int i = 0; same && i < n; i++) {
			if (removable.contains(defined[i].getOrdinal())) {
				continue;
			}
			same = k < after.length && after[k].getOffset() == offsets[i] &&
				after[k].getLength() == defined[i].getLength();
			k++;
		}
		if (!same || k != after.length) {
			struct.replaceWith(original);
			removeSlow(struct);
		}
	}

	/**
	 * Whether member `next` keeps its offset when the padding before it is removed: true or false, or null when the
	 * scratch structure cannot answer (Ghidra's own test decides).
	 */
	private static Boolean fitsWithout(Structure struct, DataTypeManager dtm, DataTypeComponent[] defined,
			int prev, int next) {
		DataTypeComponent nx = defined[next];
		if (nx.isBitFieldComponent() || nx.getLength() == 0 || nx.isZeroBitFieldComponent()) {
			return null;
		}
		DataTypeComponent pv = prev >= 0 ? defined[prev] : null;
		if (pv != null && (pv.isBitFieldComponent() || pv.getLength() == 0)) {
			return null;
		}
		StructureDataType scratch = new StructureDataType("padding_test", 0, dtm);
		if (struct.hasDefaultPacking()) {
			scratch.setToDefaultPacking();
		}
		else {
			scratch.setExplicitPackingValue(struct.getExplicitPackingValue());
		}
		int fillTo = pv != null ? pv.getOffset() : 0;
		if (fillTo > 0) {
			scratch.add(new ArrayDataType(CharDataType.dataType, fillTo, 1, dtm), "fill", null);
		}
		if (pv != null) {
			DataTypeComponent p = scratch.add(pv.getDataType(), pv.getLength(), "prev", null);
			if (p.getOffset() != pv.getOffset()) {
				return null;
			}
		}
		DataTypeComponent q = scratch.add(nx.getDataType(), nx.getLength(), "next", null);
		return q.getOffset() == nx.getOffset();
	}
}
