.. SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
.. SPDX-License-Identifier: MIT

################
Call List Format
################

A call list is a flat list of Godot calls with registers. This document is the reference for its bytes. ``tests/gold/small.gdcalls`` is an example.

The operation numbers are those of the matching `godot-sandbox <https://github.com/libriscv/godot-sandbox>`__ system calls, less their base.

Most of a call list is textures, vertices, animation keys and sound, so the format is binary. To read one as text, see `GDScript <command-line-interface.rst#gdscript>`__.

.. contents::
   :depth: 2
   :local:
   :backlinks: none

Encoding
========

.. list-table::
   :header-rows: 1

   * - Type
     - Bytes
   * - ``u32``
     - An unsigned 32-bit integer, little-endian.
   * - ``data``
     - As many bytes as the ``u32`` before it says, then zeros up to a multiple of 4. The length does not count the zeros.
   * - ``text``
     - A ``u32`` length in bytes, then UTF-8 as ``data``. There is no terminator.
   * - ``register``
     - A ``u32`` that names a register, counted from 0.

A register holds one Godot value. All registers start as null, and any instruction may replace what a register holds. Register 0 must hold the finished scene at the end.

Header
======

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Value
   * - Marker
     - 4 bytes
     - ``GTAP``
   * - Version
     - ``u32``
     - 1
   * - Instructions
     - ``u32``
     - The number of instructions that follow.
   * - Registers
     - ``u32``
     - The number of registers: at least 1, and at most the number of instructions plus 1.

The instructions follow at once. Nothing may follow the last one.

Instructions
============

Each instruction is a ``u32`` operation number and then its fields, in the order given.

.. list-table::
   :header-rows: 1

   * - Number
     - Instruction
     - Fields
   * - 1
     - `CALL`_
     - result, object, method, argument count, arguments
   * - 17
     - `CREATE_VALUE`_
     - result, length, value
   * - 32
     - `CREATE_OBJECT`_
     - result, kind, class
   * - 45
     - `GET`_
     - result, object, property
   * - 46
     - `SET`_
     - object, property, value

CALL
----

Calls a method and keeps what it returns.

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Meaning
   * - result
     - ``register``
     - Receives the returned value.
   * - object
     - ``u32``
     - The register to call, or ``0xffffffff`` for a `maker <#makers>`__.
   * - method
     - ``text``
     - One of the `allowed methods`_, or the name of a maker.
   * - argument count
     - ``u32``
     - The number of arguments.
   * - arguments
     - ``register`` each
     - The arguments.

CREATE_VALUE
------------

Puts a constant in a register.

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Meaning
   * - result
     - ``register``
     - Receives the value.
   * - length
     - ``u32``
     - The length of the value in bytes.
   * - value
     - ``data``
     - The bytes that Godot's ``var_to_bytes()`` gives for a value without objects.

To put an object in an array or dictionary, create it empty, then call ``push_back`` or ``set``.

CREATE_OBJECT
-------------

Creates a node or a resource.

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Meaning
   * - result
     - ``register``
     - Receives the object.
   * - kind
     - ``u32``
     - 0 for a node, 1 for a resource.
   * - class
     - ``text``
     - The Godot class, such as ``Node3D``. It cannot be empty.

The guest does not know Godot's classes, so it does not check the name or the properties that are set. Two resource classes are real in the guest:

* ``PackedScene``, which has ``pack``.
* ``GDScript``. Set its code as the property ``script/source``.

GET
---

Reads a property of an object. The property must have been set, or be one that every node or resource has.

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Meaning
   * - result
     - ``register``
     - Receives the value.
   * - object
     - ``register``
     - The object.
   * - property
     - ``text``
     - The name of the property.

SET
---

Sets a property of an object.

.. list-table::
   :header-rows: 1

   * - Field
     - Type
     - Meaning
   * - object
     - ``register``
     - The object.
   * - property
     - ``text``
     - The name of the property.
   * - value
     - ``register``
     - The new value.

Set a node's ``owner`` after ``add_child``. As in Godot, a node without an owner is not saved.

.. note:: The order around ``script`` matters, for nodes and resources. Set the object's own properties first, then ``script``, then the variables that the script exports. Godot drops a variable that comes before its script when it loads the scene.

Allowed methods
===============

No other method can be called.

.. list-table::
   :header-rows: 1

   * - Object
     - Method
     - Arguments
   * - Array
     - ``push_back``
     - A value.
   * - Dictionary
     - ``set``
     - A key and a value.
   * - Node
     - ``add_child``
     - A node.
   * - Node
     - ``add_to_group``
     - The group's name, and whether the group is saved.
   * - PackedScene
     - ``pack``
     - The root node.

Makers
======

A maker is a function of the guest that turns raw data into the bytes Godot stores. Call it with ``0xffffffff`` as the object.

.. note:: Stock Godot does not have the makers. A call list made from a scene never uses them, because it holds the finished bytes.

mesh_surface
------------

Runs Godot's own mesh packer on a surface of triangles, and returns a dictionary in the form that ``ArrayMesh`` saves in ``_surfaces``.

.. list-table::
   :header-rows: 1

   * - Argument
     - Value
   * - 1
     - The surface arrays, as for ``ArrayMesh.add_surface_from_arrays``.
   * - 2
     - An array of blend shapes. It may be empty.
   * - 3
     - The material, or null.
   * - 4 (optional)
     - The format flags, as an integer.

basis_texture
-------------

Encodes a Basis Universal texture with all its mip levels, and returns the bytes that ``PortableCompressedTexture2D`` saves in ``_data``.

.. list-table::
   :header-rows: 1

   * - Argument
     - Value
   * - 1
     - The pixels as a ``PackedByteArray``, without gaps. For kinds 0 to 3: red, green, blue and alpha, one byte each. For kind 4: red, green and blue, each a little-endian 16-bit half float, as in Godot's ``FORMAT_RGBH``.
   * - 2
     - The width, from 1 to 16384.
   * - 3
     - The height, from 1 to 16384.
   * - 4
     - The kind: 0 for color, 1 for a normal map, 2 for other data, 3 for color with a cut-out, 4 for HDR color.

.. warning:: ``basis_texture`` needs a Vulkan GPU.

HDR textures (kind 4) need version 0.3.0 or later. They are stored as UASTC HDR 4x4, which Godot turns into BC6H, ASTC HDR or RGBE9995, whichever the player's GPU supports. The pixels are linear light, and 1.0 is the white of an ordinary texture. The format has no alpha, no sign and no infinity:

* A negative value becomes 0.
* Infinity becomes 65504, the largest half float.
* A NaN is refused.
* An image whose sides are not multiples of 4 is stretched to the next multiple, as Godot does. The texture keeps its own size in ``size_override``.

Example
=======

This is a whole call list, for a scene with one ``Node3D`` named "Root". It is ``tests/gold/root.gdcalls``. ::

    47544150 01000000 05000000 04000000    marker, version 1, 5 instructions, 4 registers
    20000000 01000000 00000000             CREATE_OBJECT: register 1, a node
    06000000 4e6f646533440000                "Node3D"
    11000000 02000000 0c000000             CREATE_VALUE: register 2, 12 bytes
    04000000 04000000 526f6f74               the String "Root"
    2e000000 01000000                      SET: on register 1
    04000000 6e616d65 02000000               "name", to register 2
    20000000 00000000 01000000             CREATE_OBJECT: register 0, a resource
    0b000000 5061636b65645363656e6500        "PackedScene"
    01000000 03000000 00000000             CALL: result in register 3, on register 0
    04000000 7061636b                        "pack"
    01000000 01000000                        1 argument, register 1

Refusals
========

A call list that breaks a rule is refused. The program prints a message that starts with ``call list:``, writes nothing and exits with code 65. Where an instruction is at fault, the message gives its number, counted from 0.

.. list-table::
   :header-rows: 1

   * - Message
     - Cause
   * - ``this is no call list``
     - The marker or the version is wrong.
   * - ``it ends early``
     - A field, or the number of instructions, reaches past the end.
   * - ``wrong number of registers``
     - There are none, or more than the instructions could fill.
   * - ``no such register``
     - A register is past the last one.
   * - ``a register holds no object``
     - ``GET`` or ``SET`` was used on another value.
   * - ``unknown instruction``
     - The operation number is not in the table above.
   * - ``bad value``
     - The bytes are not a Godot value.
   * - ``bad object``
     - The kind is not 0 or 1, or the class is empty.
   * - ``refused property``
     - The object did not take the property, or it is ``_bundled``, which only ``pack`` makes.
   * - ``unknown property``
     - The object does not have the property.
   * - ``refused call``
     - The method is not allowed on that object with those arguments, or it failed.
   * - ``no such maker``
     - The maker is unknown, or has the wrong number of arguments.
   * - ``mesh packing``
     - ``mesh_surface`` could not pack the arrays.
   * - ``texture kind``
     - The kind is not in the table for ``basis_texture``.
   * - ``texture size``, ``texture pixels`` and others that start with ``texture``
     - ``basis_texture`` was given the wrong pixels, such as too few or a NaN, or the GPU failed.
   * - ``a value holds itself``
     - An array, a dictionary or a resource contains itself.
   * - ``a value nests too deep``
     - Values are nested more than 128 deep.
   * - ``nodes nest too deep``
     - Nodes are nested more than 128 deep.
   * - ``Godot refused it``
     - Godot reported an error, such as a node that already has a parent.
   * - ``something follows the last instruction``
     - The file is longer than its instructions.
   * - ``register 0 holds no scene``
     - Register 0 is not a packed scene with a node in it.
   * - ``the scene cannot be saved``
     - Godot reported an error while saving.

Scenes that cannot be turned into calls are listed in `Known Limitations <known-limitations.rst#scenes-that-cannot-be-turned-into-calls>`__.
