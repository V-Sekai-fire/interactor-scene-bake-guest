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

HDR textures have no alpha
--------------------------

HDR textures need version 0.3.0 or later. UASTC HDR 4x4 holds red, green and blue from 0 to 65504, and Godot has no HDR form of a Basis Universal texture with alpha. Negative values become 0.

.. admonition:: Workaround

    Put the alpha in a second texture, as ``basis_texture`` kind 2.

Memory
------

There is no limit on the size of a scene but the computer's memory. The whole scene is held in memory, more than once.

Large scenes are not compressed
-------------------------------

Scenes are compressed with Zstandard, by Godot's own ``FLAG_COMPRESS``. The header of Godot's compressed files stores the full size in 32 bits, so a scene above 4 GB is saved without compression. Stock Godot opens both forms.

.. note:: The uncompressed path is tested with small scenes. It has not yet been tested with a real scene above 4 GB.

Scenes that cannot be turned into calls
---------------------------------------

A scene is refused, with a message that starts with ``scene:``, when Godot's own loader reports an error for it, or when its table of nodes is damaged in a way that would crash Godot.

Other files are not opened
--------------------------

A scene can use other files, such as an instanced scene, an inherited scene or a script. The guest gets no files, so it keeps the path, the class and the UID of each. It does not check that the file exists, or that a node which should come from it is there.

Values that Godot does not save
-------------------------------

Godot saves a ``Callable`` or ``Signal`` as an empty one, and reads a ``RID`` as a number. A scene with any of these can be turned into calls. A call list that puts a ``Callable`` with a target in a property is refused, because the scene would lose it. To save a connection, call ``connect``.

Details that change on the way
------------------------------

A scene that is turned into calls and back loads as the same nodes, properties, groups and connections. These details of the file can differ:

* The file has no UID of its own, and the names of the resources inside it are new.
* Nodes and connections can have another order in the file, if that does not change the scene.

Deep nesting
------------

A call list can nest nodes at most 1000 deep, and values or scenes inside scenes at most 128 deep, because the guest has a stack of 1 MB. A deeper scene is refused when its calls are played. In a property of a node, Godot's own ``pack`` refuses arrays and dictionaries that nest about 100 deep.

Scripts in other languages
--------------------------

The guest does not know the scripts of other languages. It takes a resource for a script when the name of its class ends in ``Script``. Resources of one scene can have scripts of at most 8 such classes. There is no limit for nodes.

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

Platforms
---------

Programs are built for Linux and Windows on x86-64. There is no build for macOS. Building needs Linux on x86-64, which includes WSL.

The gates do not test textures
------------------------------

The sealed build has no GPU, so neither the tests nor the gates test the texture encoder.
