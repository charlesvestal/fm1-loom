"""tools/loops.py's to_zero on the IR of small loops: `for (; m > 0; m--)` gets a test of its own at its end, and loses the one
at its start only where the count is sure to be above 0."""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
import loops

IR = """define dso_local void @f(ptr noundef %0, i32 noundef %1) #0 {{
  %3 = alloca ptr, align 4
  %4 = alloca i32, align 4
  store ptr %0, ptr %3, align 4
{count}  br label %7

7:                                                ; preds = %13, %2
  %8 = load i32, ptr %4, align 4
  %9 = icmp sgt i32 %8, 0
  br i1 %9, label %10, label %16

10:                                               ; preds = %7
  %11 = load ptr, ptr %3, align 4
  %12 = getelementptr inbounds nuw float, ptr %11, i32 1
  store ptr %12, ptr %3, align 4
  store float 0.000000e+00, ptr %11, align 4
  br label %13

13:                                               ; preds = %10
  %14 = load i32, ptr %4, align 4
  %15 = add nsw i32 %14, -1
  store i32 %15, ptr %4, align 4
  br label %7, !llvm.loop !13

16:                                               ; preds = %7
  ret void
}}
"""
SET = "  store i32 {}, ptr %4, align 4\n"
LESS = "  %5 = load i32, ptr %4, align 4\n  %6 = sub nsw i32 %5, {}\n  store i32 %6, ptr %4, align 4\n"
bad = 0
for name, count, kept in (("a number", SET.format(4), False), ("0", SET.format(0), True), ("a variable", SET.format("%1"), True),
                          ("4, less 4: no turn", SET.format(4) + LESS.format(4), True), ("4, then 0", SET.format(4) + SET.format(0), True),
                          ("0, then 4", SET.format(0) + SET.format(4), False)):
    out, n = loops.to_zero(IR.format(count=count))
    start = out[out.index("\n7:"):out.index("\n10:")]
    ok = n == 1 and ("br i1" in start) == kept and re.search(r"icmp ne i32 %15, 0\n  br i1 %to_zero", out)
    bad += not ok
    print(f"{'ok  ' if ok else 'FAIL'} the count is {name}: the test at the start {'stays' if 'br i1' in start else 'goes'}")
sys.exit(bad != 0)
