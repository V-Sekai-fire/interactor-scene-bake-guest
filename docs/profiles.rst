.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

########
Profiles
########

This document describes the three profiles, which set how much a scene may do when somebody opens it in Godot.

.. contents::
   :depth: 2
   :local:
   :backlinks: none

Choosing a profile
==================

A Godot scene is not only data. It can hold scripts, and these run when the scene is opened in a game. So can a call list that makes such a scene. Choose a profile with the option ``--profile``::

    user@host$ nix run . -- --profile safe < in.gdcalls > out.scn

.. list-table::
   :header-rows: 1

   * - Profile
     - Use it for
   * - ``safe``
     - Input that you do not trust, when it only has to show something.
   * - ``wrapped``
     - Input that you do not trust, when it also needs the scripts, expressions or files listed below.
   * - ``unsafe``
     - Input that you trust. This is the default.

.. warning:: The default checks nothing. Use ``safe`` or ``wrapped`` for a call list or a scene from somebody else.

Each profile allows everything that the one before it allows, and gives the same bytes for it. A profile refuses what it does not allow, and never changes a scene. The one exception is the `UID of another file <#files-of-the-project>`__, which ``wrapped`` leaves out. It works the same way for a call list and for a scene that is turned into calls.

What each profile allows
========================

.. list-table::
   :header-rows: 1

   * - Part of a scene
     - ``safe``
     - ``wrapped``
     - ``unsafe``
   * - Classes and properties
     - The ones in the list
     - The ones in the list
     - All
   * - Meshes, textures, sound and animation inside the scene
     - Yes
     - Yes
     - Yes
   * - Scripts
     - No
     - `Known scripts`_, on nodes
     - All
   * - ``advance_expression``
     - No
     - `Safe expressions`_
     - All
   * - Other files, such as an instanced scene
     - No
     - `Files of the project`_
     - All
   * - Connections
     - No
     - To a `listed method`_
     - All
   * - Scenes inside the scene
     - Yes, with the same rules
     - Yes, with the same rules
     - All
   * - Shaders
     - No
     - No
     - All

These parts need ``unsafe``, whatever their value:

* A class or a property that is not in the list. Among them are the classes that reach the network, files and other programs.
* An animation track that calls a method.
* An animation track that sets a property which is not in the list, or which holds a script, an expression or a path.
* A path to a node outside the scene, an absolute path, or one with a unique name (``%Name``). Unique names can be found in the scene around this one.
* An ``AnimationPlayer`` or ``AnimationTree`` as the root without ``root_node``, because the default is the node above it.
* An exported node, and the variables of a script.
* Metadata whose name starts with an underscore, except ``_edit_lock_`` and ``_edit_group_``. The editor reads the others.
* A ``Callable``, a ``Signal`` or a ``RID`` as a value.

Shaders need ``unsafe`` because a shader is a program. It can keep the GPU busy until the driver stops it, and it can include other files. The materials ``StandardMaterial3D`` and ``ORMMaterial3D`` are allowed, because Godot writes their shaders.

The checks look at the values of the finished scene, and not only at the calls. They also look at values that no node uses, because Godot loads these too.

The list
========

The classes and properties are listed in `guest/profiles.txt <../guest/profiles.txt>`__. The names were taken from Godot 4.8 and reviewed by hand. Anything that is not in the file is refused below ``unsafe``, so a class that a later Godot adds is refused until somebody lists it.

To compare the list with a Godot, run this. It prints what the list names and Godot lacks, and what the list leaves out::

    user@host$ godot --headless -s tools/list_properties.gd -- guest/profiles.txt

What wrapped adds
=================

Known scripts
-------------

The guest carries the scripts that ``wrapped`` allows. A call list gets one by its name, with the maker `known_script <call-list-format.rst#known-script>`__. A script with exactly the same text is allowed too, however it got into the scene.

.. list-table::
   :header-rows: 1

   * - Name
     - What it does
   * - ``performer``
     - Has a variable ``performing`` for the expressions of a node named "Tree". It is true at the start and until the clip "perform" has ended. The methods ``perform`` and ``stop`` set it. The Atelier editor gives this script to its characters.
   * - ``performer_idle``
     - The same variable and methods, but it is false at the start, and only ``stop`` ends it.

Safe expressions
----------------

Godot evaluates the ``advance_expression`` of a transition in a state machine. ``wrapped`` allows names joined with ``and`` and ``or``, each after any number of ``not``. A name has small letters, digits and underscores. For example::

    performing
    not performing and ready

There are no brackets, calls, members or numbers, so the expression can only read variables. The maker `safe_expression <call-list-format.rst#safe-expression>`__ checks a text on its own.

Files of the project
--------------------

A path must start with ``res://`` and cannot hold ``..``. The class must be in the list, and the file must have an extension that the list names.

The UID of a file is left out, because Godot would follow it and not the path. Without a UID, Godot opens the file at the path. The scene looks the same, but Godot no longer finds a file that was moved. A message on standard error names each file::

    scene: left out the UID of res://child.tscn

.. warning:: The guest does not open other files. A scene of your project that is named here can have any script. Use ``wrapped`` only in a project whose files you trust.

Listed method
-------------

A signal can be connected to ``show``, ``hide``, ``play``, ``stop``, ``pause``, ``start`` and ``perform``, without bound values. The node must be made in this scene, and not come from another one.

What a profile does not check
=============================

A profile limits what a scene can reach. It does not check these:

* The contents of meshes, textures and sound. Godot reads them when the scene is opened.
* How large or slow the scene is. A small call list can make a scene that needs much memory or time.
* What is shown, written or heard.
* The GDScript that ``nix run .#gdscript`` writes. It runs in stock Godot, without the guest.

Refusals
========

The program exits with code 65 and writes nothing. The message names the first part that was refused, and a profile that allows it::

    call list: refused property advance_expression: needs the profile wrapped

A wider profile can then refuse another part.

Where the check is made
=======================

The guest makes the check, before it writes anything. The host passes the name of the profile to the guest, which stops with code 64 if it gets no name or one that it does not know.

Credits
=======

The three profiles follow the safety levels 1, 2 and 3 of V-Sekai's `wasgo <https://github.com/V-Sekai/wasgo/blob/main/docs/wasgo_lifecycle.md>`__, and its rule that each level includes the ones below it.
