.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

#################
Known Limitations
#################

``scene-bake`` has limitations, some of which may be addressed in future versions.

.. contents::
   :depth: 2
   :local:
   :backlinks: none

Design limitations
==================

These limitations come from design decisions and are unlikely to change in the short term.

Textures need a GPU
-------------------

Encoding a texture needs a GPU with a Vulkan driver. There is no CPU path. Everything else works without a GPU, including turning a scene with textures back into calls.

.. admonition:: Workaround

    Use ``--probe`` to check the system before you rely on it. In WSL, where a Vulkan GPU may be missing, use a Windows program instead.

Memory
------

There is no limit on the size of a scene but the computer's memory. The whole scene is held in memory, more than once.

Large scenes are not compressed
-------------------------------

Scenes are compressed with Zstandard, by Godot's own ``FLAG_COMPRESS``. The header of Godot's compressed files stores the full size in 32 bits, so a scene above 4 GB is saved without compression. Stock Godot opens both forms.

.. note:: The uncompressed path is tested with small scenes. It has not yet been tested with a real scene above 4 GB.

Scenes that cannot be turned into calls
---------------------------------------

A call list cannot say everything that a scene can hold. A scene is refused, with a message that starts with ``scene:``, when it holds any of the following:

* an instanced scene, or a node that comes from another scene
* editable instances
* a signal connection
* an exported node
* a packed scene inside a property
* a ``RID``, ``Callable`` or ``Signal`` value
* anything that Godot's own loader reports as an error

.. admonition:: Workaround

    In the Godot editor, make instanced scenes local and connect signals from a script before you save the scene.

Meshes and textures come back as bytes
--------------------------------------

When a scene is turned into calls, its meshes and textures come out as the finished bytes, not as calls to ``mesh_surface`` and ``basis_texture``. Playing the calls gives the same scene.

Array types are not kept
------------------------

Godot's binary scenes do not store the type of a typed array or dictionary, so a scene does not keep it either.

The guest does not run in godot-sandbox
---------------------------------------

The guest reaches the GPU through system calls that only this host has. See `The GPU <architecture.rst#the-gpu>`__.

Current limitations
===================

These limitations exist now and may be removed.

The latest release is older than these pages
--------------------------------------------

The latest release is 0.1.0. Version 0.2.0, which these pages describe, is not released. Version 0.1.0:

* does not turn scenes back into calls
* does not compress scenes
* does not have ``calls_to_gdscript.py``

.. admonition:: Workaround

    Run the current version from source with ``nix run``. See `Getting Started <getting-started.rst>`__.

Platforms
---------

Programs are built for Linux and Windows on x86-64. There is no build for macOS. Building needs Linux on x86-64, which includes WSL.

The gates do not test textures
------------------------------

The sealed build has no GPU, so neither the tests nor the gates test the texture encoder.
