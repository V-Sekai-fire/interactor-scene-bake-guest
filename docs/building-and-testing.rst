.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

####################
Building and Testing
####################

This guide walks through building ``scene-bake`` from source, running its tests and gates, and installing a package.

.. contents::
   :depth: 1
   :local:
   :backlinks: none

Building with Nix
=================

To build everything in a sealed sandbox, use ``nix build``::

    user@host$ nix build

The result holds the Linux program in ``result/bin``, the guest in ``result/share/scene-bake`` and the packages in ``result/packages``.

To build in a folder that you can look into, run the build script in the development shell::

    user@host$ nix develop -c bash build.sh

The script takes Godot, libriscv, Slang and the parts of the toolchain at the versions in ``pins.json``, builds the guest and both hosts, tests them and writes the packages to ``build/packages``.

.. list-table::
   :header-rows: 1

   * - Environment variable
     - Default
     - Meaning
   * - ``WORK``
     - ``build``
     - The folder to build in.
   * - ``JOBS``
     - 6
     - How many compilers run at the same time.
   * - ``TOOLCHAIN``
     - ``build/toolchain``
     - A folder that ``tools/toolchain.sh`` wrote. The development shell sets it. Without it, the script writes the default one.

Building without Nix
====================

On **Ubuntu 24.04**, install QEMU, then build with `pixi <https://pixi.sh/>`__::

    user@host$ sudo apt install qemu-user
    user@host$ pixi run build

The toolchain
=============

The guest, both hosts and the tests are compiled by LLVM 23.1.5: ``clang``, ``lld`` and LLVM's own C++ library, unwinder and builtins. Nix takes the compiler from nixpkgs, and pixi takes it from conda-forge. ``tools/toolchain.sh`` adds what it needs to compile for another system:

.. list-table::
   :header-rows: 1

   * - Program
     - C library
     - C++ library, unwinder and builtins
   * - Guest
     - The GNU C Library 2.39 of conda-forge's ``sysroot_linux-riscv64``, linked statically.
     - Built from LLVM's source, linked statically.
   * - Linux host
     - The GNU C Library 2.28 of conda-forge's ``sysroot_linux-64``, linked dynamically.
     - Built from LLVM's source, linked statically.
   * - Windows host
     - mingw-w64 from `llvm-mingw <https://github.com/mstorsjo/llvm-mingw>`__, for the Universal C Runtime of Windows 10 and newer.
     - LLVM's, also from llvm-mingw, linked statically.

The C libraries are the publishers' own builds. The GNU C Library's were made with GCC, and nothing else in the programs was.

The Linux program runs on any x86-64 Linux with the GNU C Library 2.28 or newer. Both programs need a processor with SSE4.2 (``x86-64-v2``).

To build the toolchain on its own, use ``nix build .#toolchain``.

Testing
=======

The tests are written with `doctest <https://github.com/doctest/doctest>`__ and `contract-witness-cpp <https://github.com/V-Sekai-fire/contract-witness-cpp>`__, and run by ``ctest``. After a build, run them on its folder::

    user@host$ nix develop -c bash tests/run.sh build

They run in QEMU, each case in a process of its own, so that a refusal, a crash and a hang can be told apart.

.. list-table::
   :header-rows: 1

   * - Kind
     - What it checks
   * - Gold
     - Fixed inputs give fixed bytes, and inputs that once went wrong are refused.
   * - Invariant
     - A generated scene holds everything its calls ask for. A scene turned into calls and back is the same bytes.
   * - Profile
     - What a profile lacks is refused at any depth, in a call list and in a scene. What it allows gives the same bytes on the next one.
   * - Fuzz
     - A damaged or random input gives a valid result or a refusal, never a crash, a hang or a flood of memory.
   * - Planted defect
     - The same tests, built from a source with a known mistake, must fail.

The expected behavior comes from `Call List Format <call-list-format.rst>`__, not from the code.

Running the gates
=================

.. note:: Nothing runs by itself on a push or a pull request. Run the gates yourself, and paste the table they print in the pull request.

::

    user@host$ nix run .#gates
    user@host$ nix run .#gates -- style
    user@host$ nix run .#gates -- list
    user@host$ nix run .#gates -- status

The first command runs every gate, the second only the ones you name. ``list`` names the gates, and ``status`` prints the table of the last run.

.. list-table::
   :header-rows: 1

   * - Gate
     - What it checks
   * - ``build``
     - The sealed build and the contents of both packages.
   * - ``release``
     - The published packages are the ones pinned here, and still write the test scene. It reads the network.
   * - ``style``
     - The shell, Python and Nix files pass their linters, every file names its license, and the versions agree. The C++ and the shaders are formatted with Godot's own ``clang-format`` settings, which put braces around every block. The shaders compile with every Slang warning as an error.
   * - ``tests``
     - Every test passes, and every planted defect is caught.
   * - ``tidy``
     - The C++ passes Godot's own ``clang-tidy`` checks, which also name parameters ``p_``. ``TIDY_FIX=1`` repairs what it can.

Each script in ``gates/`` is one gate, with a control that must fail. A new one is found by its name.

Making a release
================

A release is made by hand. On GitHub, open **Actions**, choose **Release**, and select **Run workflow** on ``main``. It builds both packages, runs the gates ``build``, ``tests``, ``style`` and ``tidy``, and publishes only if they pass. To build and test without publishing, clear **Publish the release**. That works on any branch, so a pull request can be checked without a computer of your own.

The version is a `Go pseudo-version <https://go.dev/ref/mod#pseudo-versions>`__: the next patch after the last release, the time of the commit in UTC, and the start of its hash, such as ``v0.3.1-0.20261224024610-0123456789ab``. Conda allows no hyphen in a version, so the packages of that release have the version ``0.3.1.dev20261224024610_0123456789ab``.

The packages go to the `container registry <https://github.com/orgs/V-Sekai-fire/packages?repo_name=interactor-scene-bake-guest>`__ with `ORAS <https://oras.land>`__. The release has no files of its own. Its notes hold the lines to install the packages with pixi.

The gates do not test textures or the Windows program. Test them on a computer with a GPU.

Installing a release
====================

Each release has one conda package per system in the container registry. To install one, add its address and SHA-256 to a pixi manifest. The notes of a release have the lines to copy:

.. code-block:: toml

    [target.win-64.dependencies]
    scene-bake = { url = "oci://ghcr.io/v-sekai-fire/interactor-scene-bake-guest/win-64/scene-bake-0.3.0-0.tar.bz2", sha256 = "2c74bf8274006d8d850117680cdd2750006e8e446811a061bbb5a64c05ff7856" }

For Linux, use ``linux-64`` in both places, and ``10c3c085f9219d39833c48f8d18f2bcf6acdff6bea336afeee6348f80a4a21ab``.

License
=======

The source is under the MIT license. See `LICENSE <../LICENSE>`__.

The repository follows the `REUSE specification <https://reuse.software/spec-3.3/>`__. Each file names its copyright holders and license at its top, or in ``REUSE.toml`` if it cannot hold a comment. The license texts are in ``LICENSES``. To check every file, run the ``reuse`` tool::

    user@host$ nix develop -c reuse lint

Five files in ``guest`` also contain code of others:

.. list-table::
   :header-rows: 1

   * - File
     - Contains code from
     - License
   * - ``basis_texture.h``
     - Basis Universal
     - Apache-2.0
   * - ``godot_core.h``
     - Godot
     - MIT
   * - ``hdr_table.py``
     - Basis Universal
     - Apache-2.0
   * - ``play_calls.h``
     - Godot
     - MIT
   * - ``uastc_hdr.slang``
     - Basis Universal
     - Apache-2.0

The programs contain Godot (MIT), libriscv (BSD-3-Clause), Basis Universal (Apache-2.0) and the C and C++ runtimes. Each package carries their notices in ``share/scene-bake/licenses``. Those that do not come with the pinned sources are kept in ``notices``, where each name starts with ``LICENSE-``. The packages leave that prefix out.

The guest links the GNU C Library (LGPL-2.1-or-later) statically. To relink it with another version, change ``glibc-linux-riscv64`` in ``pins.json`` and run the build above.
