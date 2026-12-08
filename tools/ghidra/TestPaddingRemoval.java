// Self-test of tools/ghidra/patches/PaddingRemoval.java, run by the Ghidra workflow after patching PDB.jar and before
// any analysis: random structures laid out the way the PDB applicator builds them (members at their PDB offsets,
// gaps filled with `_padding_` char arrays, then default packing when that keeps every offset), each run through
// Ghidra's own padding removal and the linear one on copies; every member (offset, length, name, type) and the
// length must come out identical. Writes <out>/padding-removal-ok only if all do. Also times both on a large
// structure. Args: <out dir> [cases] [seed]
//@category IW8
import java.io.File;
import java.nio.file.Files;
import java.util.*;

import ghidra.app.script.GhidraScript;
import ghidra.app.util.bin.format.pdb.PaddingRemoval;
import ghidra.program.model.data.*;

public class TestPaddingRemoval extends GhidraScript {
	private Random rnd;
	private DataTypeManager dtm;

	@Override
	public void run() throws Exception {
		String[] args = getScriptArgs();
		File out = new File(args[0]);
		int cases = args.length > 1 ? Integer.parseInt(args[1]) : 3000;
		rnd = new Random(args.length > 2 ? Long.parseLong(args[2]) : 1);
		dtm = currentProgram.getDataTypeManager();
		int tx = currentProgram.startTransaction("padding test");
		int tested = 0, withPadding = 0, removedSome = 0;
		try {
			for (int c = 0; c < cases; c++) {
				Structure s = build("t" + c, 2 + rnd.nextInt(c % 10 == 0 ? 400 : 40), 0);
				if (s == null) {
					continue;
				}
				tested++;
				int pads = countPadding(s);
				if (pads > 0) {
					withPadding++;
				}
				Structure a = (Structure) s.copy(dtm);
				Structure b = (Structure) s.copy(dtm);
				PaddingRemoval.removeSlow(a);
				PaddingRemoval.remove(b, dtm);
				String da = describe(a), db = describe(b);
				if (!da.equals(db)) {
					printerr("MISMATCH case " + c + "\noriginal:\n" + describe(s) + "\nGhidra:\n" + da + "\nlinear:\n" + db);
					return;
				}
				if (countPadding(a) < pads) {
					removedSome++;
				}
			}
			println(String.format("padding removal: %d structures identical (%d with padding, %d with some removed)",
				tested, withPadding, removedSome));

			// timing on large structures
			for (int members : new int[] { 2000, 8000 }) {
				Structure big = null;
				for (int tries = 0; big == null && tries < 50; tries++) {
					big = build("big" + members + "_" + tries, members, 0);
				}
				if (big == null) {
					continue;
				}
				Structure a = (Structure) big.copy(dtm);
				Structure b = (Structure) big.copy(dtm);
				long t0 = System.nanoTime();
				PaddingRemoval.remove(b, dtm);
				long t1 = System.nanoTime();
				String slow = "skipped";
				if (members <= 2000) {
					PaddingRemoval.removeSlow(a);
					long t2 = System.nanoTime();
					slow = String.format("%.2f s", (t2 - t1) / 1e9);
					if (!describe(a).equals(describe(b))) {
						printerr("MISMATCH on the large structure of " + members + " members");
						return;
					}
				}
				println(String.format("%d members, %d paddings: linear %.3f s, Ghidra's %s", members,
					countPadding(big), (t1 - t0) / 1e9, slow));
			}
			Files.writeString(new File(out, "padding-removal-ok").toPath(), tested + " identical\n");
		}
		finally {
			currentProgram.endTransaction(tx, false);
		}
	}

	private int countPadding(Structure s) {
		int n = 0;
		for (DataTypeComponent c : s.getDefinedComponents()) {
			if ("_padding_".equals(c.getFieldName())) {
				n++;
			}
		}
		return n;
	}

	private String describe(Structure s) {
		StringBuilder b = new StringBuilder("len " + s.getLength() + "\n");
		for (DataTypeComponent c : s.getDefinedComponents()) {
			b.append(c.getOffset()).append(' ').append(c.getLength()).append(' ').append(c.getFieldName())
					.append(' ').append(c.getDataType().getName()).append(c.isBitFieldComponent() ? " bf" : "")
					.append('\n');
		}
		return b.toString();
	}

	private DataType randomType(int depth) {
		int k = rnd.nextInt(depth < 2 ? 12 : 10);
		switch (k) {
			case 0: return CharDataType.dataType;
			case 1: return ShortDataType.dataType;
			case 2: return IntegerDataType.dataType;
			case 3: return LongLongDataType.dataType;
			case 4: return FloatDataType.dataType;
			case 5: return DoubleDataType.dataType;
			case 6: return new PointerDataType(IntegerDataType.dataType, 8, dtm);
			case 7: return new ArrayDataType(ShortDataType.dataType, 1 + rnd.nextInt(5), 2, dtm);
			case 8: return new ArrayDataType(CharDataType.dataType, 1 + rnd.nextInt(9), 1, dtm);
			case 9: return new ArrayDataType(LongLongDataType.dataType, 1 + rnd.nextInt(3), 8, dtm);
			default: {
				Structure inner = build("inner" + rnd.nextInt(1 << 30), 1 + rnd.nextInt(5), depth + 1);
				return inner != null ? inner : IntegerDataType.dataType;
			}
		}
	}

	/** A structure as the PDB applicator leaves it before padding removal, or null if packing moves a member. */
	private Structure build(String name, int members, int depth) {
		StructureDataType s = new StructureDataType(name, 0, dtm);
		int cur = 0, maxAlign = 1;
		List<int[]> placed = new ArrayList<>();
		for (int m = 0; m < members; m++) {
			if (depth == 0 && rnd.nextInt(25) == 0) {
				// a bit-field group: an int unit with two fields
				int off = align(cur, 4);
				if (off > cur) {
					s.insertAtOffset(cur, new ArrayDataType(CharDataType.dataType, off - cur, 1, dtm), off - cur,
						"_padding_", null);
				}
				try {
					s.insertBitFieldAt(off, 4, 0, IntegerDataType.dataType, 3, "bf" + m + "a", null);
					s.insertBitFieldAt(off, 4, 3, IntegerDataType.dataType, 5, "bf" + m + "b", null);
				}
				catch (Exception e) {
					return null;
				}
				cur = off + 4;
				maxAlign = Math.max(maxAlign, 4);
				continue;
			}
			DataType t = randomType(depth);
			int a = Math.max(1, t.getAlignment());
			int off = align(cur, a);
			if (rnd.nextInt(6) == 0) {
				off += a * (1 + rnd.nextInt(3)); // a gap packing does not explain: its padding must stay
			}
			if (off > cur) {
				s.insertAtOffset(cur, new ArrayDataType(CharDataType.dataType, off - cur, 1, dtm), off - cur,
					"_padding_", null);
			}
			s.insertAtOffset(off, t, t.getLength(), "m" + m, null);
			placed.add(new int[] { off, t.getLength() });
			cur = off + t.getLength();
			maxAlign = Math.max(maxAlign, a);
		}
		int len = align(cur, maxAlign);
		if (rnd.nextInt(8) == 0) {
			len += maxAlign; // trailing padding packing does not explain
		}
		if (len > cur) {
			s.insertAtOffset(cur, new ArrayDataType(CharDataType.dataType, len - cur, 1, dtm), len - cur,
				"_padding_", null);
		}
		// packing must keep every member in place (DefaultCompositeMember.isGoodAlignment), as it does before
		// removeUnnecessaryPadding is called
		int[] before = Arrays.stream(s.getDefinedComponents()).mapToInt(DataTypeComponent::getOffset).toArray();
		int lenBefore = s.getLength();
		s.setToDefaultPacking();
		int[] after = Arrays.stream(s.getDefinedComponents()).mapToInt(DataTypeComponent::getOffset).toArray();
		if (s.getLength() != lenBefore || !Arrays.equals(before, after)) {
			return null;
		}
		return s;
	}

	private static int align(int v, int a) {
		return (v + a - 1) / a * a;
	}
}
