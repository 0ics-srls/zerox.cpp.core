# 01 — Extraction: the generic nucleus becomes zerox.cpp.core

**Date:** 2026-12-21

## Where it comes from
The SimBi app (an iPhone/iPad/Mac billiards trainer) rebuilt its C++23 nucleus from scratch in December 2026. Its
generic part — records described beside their struct, the SQLite repository, the record service, settings, jobs,
the C door's frame — was separated inside SimBi's repository into the folder `zerox.cpp.core/` (SimBi's plans
part 8 and part 9), then taken out into this repository.

## The owner's decisions (2026-12-21)
- «mi piacerebbe avere zerox.cpp.core», like the owner's `zerox.csharp.core`; the reason: «così tu parti con
  progetto strutturato e mantieni design pulito».
- Public repository `github.com/0ics-srls/zerox.cpp.core`; names `zerox::<layer>`, targets `zerox_<layer>`; apps
  use it as a git submodule pinned to a tag, in `externals/`.
- «la libreria deve essere perfetta», «deve avere versione», MIT license, copyright Ladislav Sopko and 0ics srls.

## The five knots cut before the move (SimBi part 8)
1. A change notice carried SimBi's record kinds → `Change{table, id}`, the table from `Describe<T>::table`.
2. The settings' prefixes were SimBi's literals → derived from the app's name.
3. The bootstrap read the process's argv and built SimBi's composition → `read_settings(app_name, own_arguments)`;
   the host passes its arguments.
4. The C door's frame was mixed with SimBi's C names → the kit (`Area_states`, the per-thread refusal, the PFR
   conversion over any C name struct).
5. The repository and the seeder included SimBi's schemas → the app includes its schemas from one header before the
   library's.

## Packaging (SimBi part 9)
The version in the code (`zerox/core/version.hpp`, generated from `project()`), namespaced aliases, C++23 as a usage
requirement, the library's tests built only when it is the project built (`ZEROX_CPP_CORE_TESTS`).

Not done, and why: install and export of a CMake package — the dependencies come from FetchContent and `boost_pfr`
and `asio` are local INTERFACE targets with no package to export. They come with the multiplatform step.

## The history
This repository starts at v0.1.0 with one commit: the files' history before it is in SimBi's repository, which is
private.
