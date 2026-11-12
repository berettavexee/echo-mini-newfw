# Favourites and the log file

Favourites, settings, resume state, the fault record and the circular log share
`NEWFWLOG.TXT`, at the root of the internal memory. The player does not create
or extend this file. It writes only to sectors already allocated to it.

Create a contiguous log file on a computer with
`python3 fw/tools/mklog.py /path/to/the/player`. The default is 1 MiB. Favourites
need at least 32 KiB (`--size-kib 32`); smaller files still hold the log, fault
record and state. Replacing the file removes the records it held.

The last two sectors hold the fault record and state, as before. When the file
is at least 32 KiB, 16 sectors immediately before them are reserved for UI
records, reducing the log ring by that much. The first eight reserved sectors
hold eight favourites each, with a checksum per sector. A record keeps the
starting cluster, file size, codec and a short name; for a card track it also
keeps the volume serial. Favourites on another card are not shown. Moving or
replacing a file can invalidate its old record; remove it and add the file again.

Playing Favourites snapshots the visible list into the play queue. Like a
library list, it is written to `NEWFWQ.DAT` when possible, so playback can resume
from the saved queue after power off. The queue and library use their own files;
neither is stored in the log.

Older firmware that does not reserve these sectors may eventually overwrite
favourites when its circular log wraps. It does not read the new settings block.
