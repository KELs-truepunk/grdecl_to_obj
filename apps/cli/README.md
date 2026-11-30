# Консольные утилиты

Три цели, которые не требуют Qt/VTK и Petrel:

| Утилита | Назначение |
|---|---|
| `grdecl_cli <deck> [--no-mesh] [keyword]...` | разбор deck: SPECGRID, COORD/ZCORN/ACTNUM, активные ячейки, обычная сетка |
| `grdecl_bench <deck> [--grid] [--pitch ...] [--layer ...]` | время по стадиям + контрольная сумма вершин (проверка детерминизма) |
| `grdecl_export <deck> <out.stl\|obj\|ply> [options]` | пакетный экспорт печатной модели — аналог кнопок «Построить» + «Сохранить» |

Примеры:

```sh
grdecl_cli deck.GRDECL --no-mesh
grdecl_bench deck.GRDECL
GRDECL_NO_THREADS=1 grdecl_bench deck.GRDECL
grdecl_export deck.GRDECL body.stl --code 5 --size 140 --pitch 0.25 --layer 0
```

Свойство ищется рядом с deck (`paramaters/`, `parameters`, `Paramaters`) или
задаётся флагом `--property`. Полный список флагов и параметров печати —
`../../README.md`.
