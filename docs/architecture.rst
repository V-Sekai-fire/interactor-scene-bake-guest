.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

############
Architecture
############

This document describes how ``scene-bake`` works inside. You do not need it to use the program.

.. contents::
   :depth: 1
   :local:
   :backlinks: none

Overview
========

There are two programs:

* The **guest** (``scene-guest.elf``) is a cut-down Godot 4.8, built for RISC-V. It plays the calls and saves the scene with Godot's own ``PackedScene`` and binary saver. It gets no files and no network.

* The **host** (``scene-bake``) runs the guest in `libriscv <https://github.com/libriscv/libriscv>`__. It passes standard input and output through, and lends the guest a GPU.

Stand-in classes
================

The guest does not contain Godot's scene classes. Every node is a ``MissingNode`` and every resource a ``MissingResource``, which record what is set on them. They are saved under their real class names, so stock Godot loads the real classes and nothing is missing.

The one exception is ``GDScript``, because Godot refuses a ``MissingResource`` as a script. The guest has a small class of that name that only holds the code.

The inverse
===========

The guest reads a scene with Godot's own loader and writes the calls that build it again. Whatever a call list cannot say stops it with a message, so no scene is changed without notice.

Repeatable output
=================

The same input gives the same bytes. Godot would give each node a random number, so the guest numbers the nodes in tree order instead.

Damaged input
=============

A damaged scene can name billions of entries. While the guest reads a scene, the first error, a read past the end or an allocation far beyond the size of the scene stops it.

Makers
======

Two calls make bytes in the guest. ``mesh_surface`` runs Godot's mesh packer, and ``basis_texture`` writes a Basis Universal texture with all its mip levels. See `Makers <call-list-format.rst#makers>`__.

The GPU
=======

The texture encoders pick UASTC blocks on the GPU: ``guest/uastc.slang`` for ordinary textures and ``guest/uastc_hdr.slang`` for HDR textures. The HDR encoder keeps to the ASTC blocks that become BC6H, and weighs the error of both forms. The guest reaches the GPU through five system calls, which the host answers with Vulkan. They follow Godot's ``RenderingDevice``.

.. list-table::
   :header-rows: 1

   * - System call
     - Purpose
   * - 470
     - Create a shader.
   * - 471
     - Create a storage buffer.
   * - 472
     - Dispatch.
   * - 473
     - Read a buffer.
   * - 474
     - Free a shader or buffer.

The host opens the GPU at the first of these calls, so a call list without textures needs none.

.. note:: These are not godot-sandbox's system calls, so this guest does not run there.

Translation
===========

The guest is translated ahead of time. ``host/translate.cpp`` has libriscv write the whole guest as C, which ``clang`` compiles into the host. Nothing is compiled on the user's computer. A host refuses any other guest, so there is no slow path.

.. warning:: A host and its guest are a pair. Changing the guest means building the host again.

Memory
======

The host reserves 1 TB of addresses for the guest. This is not memory: the system hands out memory as the guest first touches it.

The cut
=======

The guest links only a part of Godot. Functions the linker cannot find get a stub that stops the guest with the function's name.
