## Description

<!-- What does this PR change, and why? Link the issue it closes (e.g. "Closes #123"). -->

Closes #

## Type of change

- [ ] Bug fix (non-breaking)
- [ ] New feature (non-breaking)
- [ ] Breaking change (fix or feature that changes the public API)
- [ ] Documentation / tooling only

## Verification checklist

- [ ] No `new` / `malloc` introduced into `src/` (link-time zero-heap proof stays green)
- [ ] 100% line / function / branch coverage of `src/` maintained
- [ ] `clang-tidy` (warnings as errors) and `cppcheck --enable=all` clean
- [ ] Unit tests pass (`ctest`) on GCC and Clang, with `-fno-exceptions -fno-rtti`
- [ ] `arduino-lint --compliance strict` passes
- [ ] All five version-bearing files in sync on `version`: `library.properties`, `library.json`,
      `idf_component.yml`, `CMakeLists.txt`, `src/ConsoleCore.h`
- [ ] `CHANGELOG.md` updated under `[Unreleased]` for user-facing changes
- [ ] No new dependency added to the core (or justified below)

## Policy & licensing

- This PR follows the project's **PR-only** policy: there are no direct pushes to `main` or any
  other branch — every change goes through a Pull Request from a fork targeting `main`.
- By opening this PR you certify that you have the legal right to license your contributions
  under the project's [MIT License](LICENSE), and that no third-party or copyleft code is added
  to `src/` without prior maintainer approval and explicit attribution.
- This project adheres to the [Code of Conduct](CODE_OF_CONDUCT.md); security issues belong in
  [SECURITY.md](SECURITY.md), not in public comments.

## Notes for reviewers

<!-- Anything subtle: consteval rules touched, size/RAM deltas, escape-sequence handling, etc. -->
