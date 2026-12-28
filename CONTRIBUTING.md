# Contributing to Hyperlands

Hyperlands is for the M-VAVE FM-1 only. Bug reports, ideas and code are all welcome, and you don't need to be a
programmer to help.

| What | Where |
|---|---|
| Something is wrong | [Report a bug](https://github.com/brian-cervino/hyperlands/issues/new?template=bug_report.yml) |
| Something you'd like added or changed | [Share an idea](https://github.com/brian-cervino/hyperlands/issues/new?template=idea.yml) |
| How something works | The [Field Guide](https://brian-cervino.github.io/hyperlands/guide/), or [ask a question](https://github.com/brian-cervino/hyperlands/issues/new?template=question.yml) |
| Using Hyperlands' code in your own firmware | [DEVELOPERS.md](DEVELOPERS.md) |

You need a free GitHub account to post. Please look through the
[open issues](https://github.com/brian-cervino/hyperlands/issues) first: if yours is there, add a comment or a thumbs up.
Not every idea will fit or can be promised, but all of them are read.

Hyperlands is built on [Felucca](https://github.com/hugelton/Felucca), but it's a separate project. Please report
Hyperlands problems here, not there.

## Reporting a bug

The most useful things to include:

- your Hyperlands version: tap GLO and go to the last page, INFO;
- what you did, step by step, so it can be repeated;
- for crashes and crackles, the sounds, kits and effects that were on;
- a photo or short video if you can.

## Pull requests

AI-assisted changes are fine, with the same bar for everyone:

- keep it small and focused on one thing. For anything big, share the idea first;
- understand the change and be able to explain it;
- test it on a real FM-1, or say clearly that you haven't;
- run `tests/run_tests.sh` (see [BUILDING.md](BUILDING.md));
- start new files with the GPL-3.0-only SPDX header, and credit any code that comes from elsewhere.

By contributing you agree that your contribution is licensed under GPL-3.0-only.

Two folders are shared with other projects and keep their own licences: `firmware/engines/`
([Felucca-Engines](https://github.com/hugelton/Felucca-Engines), MIT) and `firmware/bsp/`
([felucca-bsp](https://github.com/hugelton/felucca-bsp), MPL-2.0). Changes to those files belong in their own
repositories.
