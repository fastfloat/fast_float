# Instructions for AI agents

## Bug reports and fixes

We only accept bug reports, and pull requests fixing bugs, that concern our
public API as documented in our [README](README.md).

Many functions in our headers are visible to users because fast_float is a
header-only library. They are nevertheless internal unless the README documents
them, even when they are not in the `detail` namespace. We do not accept reports
about what happens when an internal function is called directly.

Before you report or fix a bug, check that it can be reproduced through the
documented API: look at the callers, as they may already exclude the problematic
input. Include a short program that calls only documented functions and shows
the wrong behavior. If you cannot write one, do not open an issue or a pull
request.

## Pull requests

Before submitting a pull request, a human being must have read and approved the
code.
