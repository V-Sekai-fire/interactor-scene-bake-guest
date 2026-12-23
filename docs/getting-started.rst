.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

###############
Getting Started
###############

This guide walks through running ``scene-bake`` from source with Nix, on Linux or in the Windows Subsystem for Linux (WSL). For every option, see `Command Line Interface <command-line-interface.rst>`__.

.. contents::
   :depth: 1
   :local:
   :backlinks: none

First steps
===========

* Validate that your system is Linux on x86-64. WSL counts as Linux.

* Install `Nix <https://nixos.org/download/>`__.

* To encode textures, validate that your system has a GPU with a Vulkan driver. Nothing else needs one.

.. note:: If Nix reports that flakes are disabled, add this line to ``~/.config/nix/nix.conf``: ``experimental-features = nix-command flakes``

Get the source
==============

Clone the repository and enter it::

    user@host$ git clone https://github.com/V-Sekai-fire/interactor-scene-bake-guest
    user@host$ cd interactor-scene-bake-guest

Build a scene
=============

``tests/gold/small.gdcalls`` is a small call list without textures. Turn it into a scene::

    user@host$ nix run . < tests/gold/small.gdcalls > small.scn

.. note:: The first run builds the guest and both host programs from source, which takes a while. Later runs reuse that build.

Stock Godot 4.8 opens ``small.scn`` like any other scene.

Turn a scene back into calls
============================

Give the same command a scene, and it writes a call list. Playing that list gives the same scene::

    user@host$ nix run . < small.scn > back.gdcalls
    user@host$ nix run . < back.gdcalls | cmp - small.scn

``cmp`` prints nothing when the two are the same.

Read the calls as text
======================

A call list is binary. To read it, write it as GDScript::

    user@host$ nix run .#gdscript < back.gdcalls > back.gd

The script needs no other file. Stock Godot 4.8 runs it and saves the scene::

    user@host$ godot --headless -s back.gd -- small-again.scn

Check your GPU
==============

To find out whether your system can encode textures, use ``--probe``. It prints the GPU as JSON, or fails::

    user@host$ nix run . -- --probe
    {"gpu":"NVIDIA GeForce RTX 4090"}

When a call list has textures, name a cache file, so that later runs do not compile the texture encoder again::

    user@host$ nix run . -- --cache gpu-cache.bin < in.gdcalls > out.scn

.. warning:: There is no CPU path for textures. Without a Vulkan GPU, a call list that encodes a texture fails.

Next steps
==========

* To write your own call lists, see `Call List Format <call-list-format.rst>`__.

* To build the packages for Linux and Windows, see `Building and Testing <building-and-testing.rst>`__.

* To install a release without building it, see `Installing a release <building-and-testing.rst#installing-a-release>`__.
