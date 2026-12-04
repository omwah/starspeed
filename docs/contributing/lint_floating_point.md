# The wide simulation uses no floating point

Check 6 of `tools/lint.sh` keeps floating point out of the wide simulation, so that it comes out the
same on every compiler and machine. It covers `games/common/combat/wide`,
`games/common/flight/wide` and `games/common/script/lua_wide_fields.*`, and reports:

- the words `float` and `double`, the headers `<cmath>` and `<math.h>`, and calls such as
  `std::sqrt`, `std::sin` or `std::round`;
- floating literals: `0.5`, `.5`, `1e3`, `2.f`, `3.0f` (found by `tools/lint_float_literals.pl`,
  which leaves comments, strings and character literals alone, and does not take integer literals,
  hexadecimal numbers, `1'000` or `a[0].x` for floating ones).

Use whole numbers: the helpers of `wide_math.h` (exact square roots, the sine table, the arctangent,
Q30 products) are there for the cases that would use floating point. A path that does not exist yet
is skipped. If the lint flags something that is no floating literal, write it so that it does not
look like one (an integer, or a comment) rather than loosening the lint.
