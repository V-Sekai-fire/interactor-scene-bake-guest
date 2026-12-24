.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

#############
Documentation
#############

``scene-bake`` builds a Godot 4.8 scene (``.scn``) from a list of Godot calls, outside Godot. It also does the inverse: it reads a scene and writes the calls that build it again. A cut-down Godot runs as a RISC-V guest, and a small host program runs the guest and lends it a GPU.

.. note:: These pages describe version 0.3.0, the latest release.

* `Getting Started <getting-started.rst>`__ walks through running ``scene-bake`` with Nix and turning your first call list into a scene.

* `Command Line Interface <command-line-interface.rst>`__ describes each command, its options and its exit codes.

* `Call List Format <call-list-format.rst>`__ is the reference for the input: the header, every instruction, the methods that are allowed and what is refused.

* `Profiles <profiles.rst>`__ describes how to limit what a scene may do, for input that you do not trust.

* `Known Limitations <known-limitations.rst>`__ describes what does not work, and the workaround where there is one.

* `Architecture <architecture.rst>`__ describes how the guest, the host and the GPU fit together.

* `Building and Testing <building-and-testing.rst>`__ walks through building the packages and running the tests and gates.
