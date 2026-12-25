---
title: fpath.h
parent: API reference
grand_parent: pebble-fctx
nav_order: 3
---

# fpath.h
{: .no_toc }

Paths compiled from SVG by [fctx-compiler](../fonts.md#svg-paths). Draw them
with [`fctx_draw_commands`](fctx.md#fctx_draw_commands).

1. TOC
{:toc}

### FPath

```c
typedef struct FPath {
    uint16_t size;    // bytes of data
    uint8_t data[];
} FPath;
```

### fpath_create_from_resource

```c
FPath* fpath_create_from_resource(uint32_t resource_id);
```

Loads a compiled path into RAM. `NULL` if there is not enough memory. Free
with `fpath_destroy`.

```c
FPath* icon = fpath_create_from_resource(RESOURCE_ID_ICON_HEART);
...
fctx_draw_commands(&f, FPointZero, icon->data, icon->size);
...
fpath_destroy(icon);
```

### fpath_load_from_resource_into_buffer

```c
FPath* fpath_load_from_resource_into_buffer(uint32_t resource_id, void* buffer);
```

Loads a path into `buffer`, which must hold the resource's size plus 2
bytes. You own the buffer: do not call `fpath_destroy`.

### fpath_destroy

```c
void fpath_destroy(FPath* fpath);
```

Frees a path from `fpath_create_from_resource`.
