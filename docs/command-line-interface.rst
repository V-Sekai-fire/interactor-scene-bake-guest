.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

######################
Command Line Interface
######################

This document describes ``scene-bake`` and the tool that writes call lists as GDScript. ``scene-bake`` reads standard input and writes standard output. It decides which way to convert from the first bytes of its input.

.. contents::
   :depth: 2
   :local:
   :backlinks: none

Invocation at the command line
==============================

With Nix, the guest is added for you. Options follow ``--``::

    user@host$ nix run . -- [--cache FILE] < in.gdcalls > out.scn

From a package or a build, name the guest yourself::

    user@host$ scene-bake [--cache FILE] scene-guest.elf < in.gdcalls > out.scn

.. note:: The host and the guest belong together. A host refuses any guest but the one it was built with, so install both from the same package.

Conversions
===========

.. list-table::
   :header-rows: 1

   * - Input
     - First bytes
     - Output
   * - Call list
     - ``GTAP``
     - Scene (``.scn``)
   * - Scene
     - ``RSRC`` or, compressed, ``RSCC``
     - Call list (``.gdcalls``)

Any other input is refused.

The same input always gives the same bytes.

Options
=======

--probe
-------

Opens the GPU, prints its name as JSON and exits. It reads no input. ::

    user@host$ nix run . -- --probe
    {"gpu":"NVIDIA GeForce RTX 4090"}

Without a Vulkan GPU, it prints the reason to standard error and exits with code 70.

--cache FILE
------------

Keeps the compiled texture encoder in ``FILE``. The file is written after a run that encoded a texture, and is not used by a run that encodes none.

GDScript
========

``nix run .#gdscript`` reads a call list and writes a GDScript that makes the same calls. Without Nix, it is ``python3 tools/calls_to_gdscript.py``. ::

    user@host$ nix run . < in.scn > in.gdcalls
    user@host$ nix run .#gdscript < in.gdcalls > in.gd
    user@host$ godot --headless -s in.gd -- out.scn

There is one call on a line. Long data, such as textures, vertices, animation keys and sound, is written as compressed base64, so the script needs no other file.

If the scene uses other files, such as instanced scenes, run the script in the project that holds them, with ``--path``.

.. note:: Godot gives the nodes new numbers, because a script cannot set them. The guest keeps them.

.. note:: Use calls that were made from a scene. Stock Godot does not have the makers ``mesh_surface`` and ``basis_texture``, so a call list that uses them is refused. Calls made from a scene hold the finished bytes instead.

Exit codes
==========

Messages go to standard error.

.. list-table::
   :header-rows: 1

   * - Code
     - Meaning
   * - 0
     - The output is complete.
   * - 64
     - No guest was named. The usage is printed.
   * - 65
     - The input was refused. The message starts with ``call list:`` or ``scene:``, and nothing is written.
   * - 70
     - The host or the guest failed. For example, there is no GPU, or the guest is not the one the host was built with.
   * - 71
     - Windows only: the computer has too little free memory for the scene.
   * - 74
     - The input could not be read, or the output could not be written.

Environment variables
=====================

SCENE_BAKE_REGISTERS
--------------------

When it is set and the guest crashes, the host also prints the guest's registers.
