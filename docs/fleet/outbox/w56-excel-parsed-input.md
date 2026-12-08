### TO root — W56 parsed-input prerequisite ready (2026-10-08)

What: seven owned files listed in status/w56-excel-parsed-input.md are complete.
New d2r_excel_parsed_to_input accepts an immutable checked arena and object VA,
returns caller-owned canonical TSV, and has explicit cleanup. No callbacks,
guest writes, build registration or existing-source changes.

Why: recipe recovery and frozen replay passed GCC/Clang and both ASan+UBSan
configurations. Parsed monmode registration is exactly 68 bytes, monseq exactly
6064 bytes against sealed W50 references; host linker counts 16/60. An original
parser authored fixture removed two Expansion rows; the bridge preserves the
two survivors without scanning stale allocation tails. Evidence:
build/w56-excel-parsed-input/run-nzr9r_ek and run-vmj4_tu9. 18 inputs, drift 0.

Blocking: no for this prerequisite. The supported pair is losslessly representable;
no parsed-row compiler API needed. W55's guest-schema/callback preflight, image
mapping, direct-call replacement, runtime binding, index equivalence and lifecycle
acceptance remain separate work. Numeric validation still belongs to the compiler;
a future adapter must preflight with disposable host linkers before mutation.
Do not infer guest callback ABI or runtime activation from this bridge proof.
