# Munch-3MF converter for Snorca

The Linux AppImage includes the Munch-3MF tab and this offline converter. Conversion needs Python 3 and Bubblewrap at /usr/bin/python3 and /usr/bin/bwrap on the host. Pillow is optional for plate previews. Bubblewrap must be allowed to create user, mount and network namespaces. The wrapper confines conversion to the selected files, applies memory and CPU limits and uses an isolated network namespace.

`mange_3mf_any.py` is based on the [Munch-3MF v0.15.1 release asset](https://github.com/Dragg30000/munch-3mf/releases/tag/v0.15.1) by Dragg30000 (commit `438513a9a47d030eb8c0ec2d9bc741f235f647d7`). The upstream asset's SHA-256 is `ab053be6c07cc476588998c1cee63213a0a38e011702467d478781ec770dee19`. Snorca preserves standard 3MF color properties alongside slicer paint and reads color tables from referenced component files. The `convert` wrapper integrates the converter with Snorca's printer profiles and filament assignments.
