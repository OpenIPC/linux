.. SPDX-License-Identifier: GPL-2.0
.. c:namespace:: V4L

.. _v4l2-meta-fmt-hisi-mdu:

*******************************
V4L2_META_FMT_HISI_MDU ('HMDU')
*******************************

HiSilicon motion detection unit (MDU) results

Description
===========

The motion detection unit of the HiSilicon Hi3520D V100 SoC compares the luma
plane of a picture with a reference picture and reports, per picture, a
map of sums of absolute differences (SAD), a list of rectangles that enclose
moving areas (objects) and a few statistics. The ``hisi-mdu`` driver is a
memory-to-memory device: pictures are queued on the output queue and one
buffer of this format is returned on the metadata capture queue for each
picture.

A buffer starts with :c:type:`hisi_mdu_result`, defined in ``hisi-mdu.h``. The
header gives the byte offset of the object array and of the SAD map and their
dimensions; both lie inside the same buffer, 16-byte aligned. The size of the
buffer returned by ``VIDIOC_G_FMT`` is the worst case for the picture size set
on the output queue, the header describes what was actually written. The
format is not line based: ``width``, ``height`` and ``bytesperline`` of
:c:type:`v4l2_meta_format` are zero.

The entries of the object array are :c:type:`hisi_mdu_obj` (left, top, right,
bottom, four little endian 16-bit values); ``obj_valid`` of them are valid
(``stats.obj_count`` with the frame reference algorithm, ``stats_bg.obj_count``
with the background algorithm, where the hardware stores only the objects of
the background search and the first search yields statistics only). The SAD
map has ``sad_rows`` rows of ``sad_stride`` bytes, each row holds ``sad_cols``
little endian 8-bit or 16-bit entries (flag ``HISI_MDU_FLAG_SAD16``), one per
8x8 or 16x16 window of the picture. The bytes of the buffer that belong to none
of these (unused object entries, the padding of a SAD row) are unspecified.

Measured on a Hi3520D: the object coordinates are pixels, the right and bottom
values being the first pixel of the last 4x4 block of the object, and an 8-bit
SAD entry is the 16-bit SAD shifted right by 8.

Controls
========

The detection threshold is set with ``V4L2_CID_DETECT_MD_GLOBAL_THRESHOLD``
(sum of absolute differences of a 4x4 block, 0 to 4080). The other parameters
are the private controls defined in ``hisi-mdu.h``.

The controls can be changed while streaming. A picture is processed with the
values that are current when its processing starts; the header of its result
(offsets, dimensions, ``obj_capacity``, ``HISI_MDU_FLAG_BACKGROUND``,
``HISI_MDU_FLAG_SAD16``) describes those values, whatever is set afterwards.

Errors
======

A picture the hardware did not process cleanly (bus or configuration error,
timeout, no answer) is returned with ``V4L2_BUF_FLAG_ERROR`` set on the
metadata buffer. The buffer then holds the header only: ``flags`` has
``HISI_MDU_FLAG_ERROR``, ``status`` gives the cause as reported by the
hardware (zero when it did not answer or could not be powered) and the
statistics and ``obj_valid`` are zero.

Reference picture
=================

The reference picture of the frame reference algorithm is the previous picture
of the output queue. The driver keeps that buffer until the next picture has
been processed, so the output queue always has at least three buffers (a
smaller ``VIDIOC_REQBUFS`` or ``VIDIOC_CREATE_BUFS`` count is raised). The
first picture of a stream is compared with itself (flag
``HISI_MDU_FLAG_FIRST``).

Structures
==========

.. kernel-doc:: include/uapi/linux/hisi-mdu.h
    :identifiers: hisi_mdu_obj hisi_mdu_stats hisi_mdu_result
