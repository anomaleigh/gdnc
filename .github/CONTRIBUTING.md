# Contributing to GDNC

Thank you for helping. Bug reports, tests and fixes are all welcome.

## Reporting a bug

Open an issue with:

- the smallest script or project that shows it
- what the interpreted game does, and what the compiled one does
- your GDNC and Godot versions, your platform, and whether it was a debug
  or release export

If you know the cause or have a fix, say so.

## Sending a pull request

- **Fixes and tests:** send them straight away. Please keep each pull
  request to one change.
- **New features, optimisations or large changes:** open an issue first, so
  we can agree on the approach before you spend time on it.

Every change follows two rules:

1. A compiled game behaves exactly as it does in GDScript: the same output
   and the same errors, in the same order.
2. Compiled code is never slower than interpreted code. For a change made
   for speed, include your timings from before and after.

A bug fix needs a test that fails without it. Tests are GDScript files in
`tests/conformance/gdnc/`; see the
[tests' README](../tests/conformance/README.md). If you can't run them,
send the change anyway and say what you did test.

[docs/architecture.md](../docs/architecture.md) explains how the parts fit
together.

## What happens next

Development happens in a private repository, and this one is updated with
each release. That means:

- `main` here is the last release, so a bug may already be fixed for the
  next one.
- An accepted pull request is tested privately first, then merged here just
  before the next release. It may stay open for a while after we accept it.
- You're credited in the [changelog](../CHANGELOG.md), and your commits stay
  in your name.
