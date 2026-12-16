# SET-41. Native settings latency from b7aad67 to 64edb7b

The [performance report](settings-performance.md#follow-up-acceptance)
describes the build and fixture. Six alternating process pairs passed the same
navigation, draft, type and persistence checks. The recorded operation sequence,
dialog dimensions and scale matched in all twelve processes.

Each timing cell shows **p50 / p95 in milliseconds**, with linear interpolation
between ordered observations. N counts observations per revision. Handler ends
on synchronous return. Paint ends when the event dispatch containing the first
dialog or popup paint returns. Settled includes draining the event queue.
The first pitch filter also waits for the family selector to become usable.
Close and Cancel do not require a paint. Their paint columns measure return
from the action. Settling excludes the recurring serial inventory timer.

## First cycle

These are first opens within each process, in execution order. No OS cache flush
was performed. Ranges in the operation column refer to paint, before and after.

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Application (47.5–59.0 → 50.1–61.8) | 6 | 30.66 / 35.37 | 31.13 / 39.59 | 50.57 / 57.43 | 54.88 / 61.48 | 57.99 / 64.68 | 62.91 / 72.71 |
| Workspace (34.0–36.9 → 32.7–41.4) | 6 | 19.75 / 20.14 | 19.16 / 21.04 | 35.34 / 36.75 | 34.70 / 39.96 | 44.25 / 46.63 | 41.29 / 48.13 |
| Session (34.0–41.8 → 30.8–35.3) | 6 | 19.89 / 23.08 | 17.53 / 19.07 | 35.76 / 40.78 | 31.08 / 35.09 | 44.54 / 53.04 | 38.80 / 45.30 |
| Terminal (37.6–44.6 → 35.8–46.5) | 6 | 24.11 / 24.78 | 23.33 / 26.85 | 38.91 / 43.67 | 37.39 / 44.54 | 50.07 / 103.82 | 47.00 / 57.29 |

## Objects per initial dialog

Counts are medians over all cycles. Widgets include descendants. Editors,
forms and models are also counted independently.

| Scope | Models before → after | Forms | Editors | Widgets |
| --- | ---: | ---: | ---: | ---: |
| Application | 1 → 1 | 1 → 1 | 4 → 4 | 147 → 141 |
| Workspace | 1 → 1 | 1 → 1 | 16 → 16 | 210 → 193 |
| Session | 1 → 1 | 1 → 1 | 16 → 16 | 207 → 190 |
| Terminal | 1 → 1 | 1 → 1 | 8 → 8 | 137 → 128 |

## Reopens and interaction

The following tables exclude cycle one. Visit and return cover the first and
second navigation passes, including the last step back to the initial page.
Typing pools the four characters of each of the two words. Individual page
IDs and clear queries appear separately.

### Application

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 17.75 / 21.57 | 17.41 / 18.54 | 34.62 / 50.09 | 32.98 / 37.55 | 41.85 / 115.22 | 40.39 / 55.96 |
| Visit | 90 | 6.91 / 11.17 | 4.78 / 8.12 | 11.30 / 17.81 | 8.64 / 12.83 | 12.29 / 18.13 | 8.82 / 13.24 |
| Return | 90 | 1.32 / 2.77 | 1.24 / 1.61 | 7.07 / 8.66 | 4.43 / 6.39 | 7.24 / 8.67 | 4.61 / 6.46 |
| Typing | 144 | 0.35 / 1.51 | 0.37 / 1.64 | 2.98 / 4.10 | 2.79 / 4.56 | 3.07 / 6.55 | 2.98 / 6.07 |
| Clear font | 18 | 0.94 / 1.04 | 0.89 / 1.02 | 4.77 / 5.44 | 4.23 / 4.87 | 6.29 / 7.47 | 5.86 / 7.49 |
| Clear baud | 18 | 0.31 / 0.40 | 0.35 / 0.58 | 1.78 / 2.23 | 1.77 / 2.92 | 4.47 / 5.30 | 3.81 / 5.83 |
| Paste font | 18 | 1.38 / 1.80 | 1.38 / 1.59 | 4.70 / 6.83 | 3.37 / 4.01 | 4.75 / 7.38 | 3.41 / 4.04 |
| No match | 18 | 0.31 / 0.52 | 0.30 / 0.36 | 2.69 / 3.13 | 2.81 / 3.19 | 2.70 / 3.19 | 2.82 / 3.22 |
| page/terminal | 18 | 10.42 / 12.76 | 7.89 / 8.61 | 15.60 / 18.22 | 12.24 / 13.86 | 15.96 / 18.55 | 12.54 / 15.22 |
| page/serial | 18 | 6.83 / 8.04 | 5.45 / 6.32 | 11.02 / 13.41 | 9.13 / 10.59 | 12.14 / 14.52 | 10.18 / 11.73 |
| page/logging | 18 | 4.96 / 5.82 | 4.78 / 5.23 | 8.10 / 9.33 | 8.03 / 9.09 | 8.35 / 11.04 | 8.21 / 9.36 |
| page/shortcuts | 18 | 8.86 / 11.72 | 4.11 / 4.39 | 14.19 / 22.90 | 7.86 / 10.79 | 14.44 / 23.17 | 8.08 / 11.79 |
| page/appearance | 18 | 1.21 / 1.41 | 1.17 / 1.27 | 8.34 / 9.60 | 7.68 / 9.34 | 8.42 / 9.90 | 7.87 / 9.36 |
| again/terminal | 18 | 1.49 / 1.77 | 1.52 / 1.72 | 7.06 / 7.72 | 4.36 / 5.87 | 7.24 / 7.86 | 4.53 / 6.02 |
| again/serial | 18 | 1.24 / 1.36 | 1.23 / 1.47 | 5.65 / 6.43 | 3.61 / 4.44 | 5.69 / 6.46 | 3.63 / 4.51 |
| again/logging | 18 | 1.30 / 1.49 | 1.28 / 1.39 | 5.93 / 7.07 | 4.10 / 4.61 | 6.07 / 7.22 | 4.23 / 4.81 |
| again/shortcuts | 18 | 2.69 / 2.90 | 1.17 / 1.30 | 7.50 / 8.60 | 4.75 / 5.40 | 7.61 / 8.73 | 4.89 / 5.53 |
| again/appearance | 18 | 1.16 / 1.30 | 1.14 / 1.29 | 8.30 / 8.95 | 5.71 / 6.77 | 8.32 / 8.97 | 5.77 / 6.82 |

### Workspace

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 20.62 / 23.98 | 18.52 / 21.07 | 35.94 / 42.00 | 34.46 / 39.05 | 43.88 / 49.07 | 42.16 / 48.32 |
| Visit | 36 | 3.93 / 7.37 | 3.52 / 5.80 | 9.09 / 12.12 | 7.32 / 10.19 | 9.76 / 13.18 | 7.91 / 12.04 |
| Return | 36 | 1.17 / 1.50 | 1.10 / 1.35 | 7.38 / 10.35 | 3.90 / 5.25 | 7.76 / 11.31 | 4.05 / 5.51 |
| Typing | 144 | 0.32 / 1.13 | 0.32 / 1.15 | 2.43 / 3.40 | 2.38 / 4.21 | 2.49 / 7.10 | 2.50 / 8.09 |
| Clear font | 18 | 0.88 / 1.06 | 0.90 / 1.20 | 4.83 / 5.51 | 4.36 / 5.31 | 6.40 / 8.44 | 6.03 / 7.58 |
| Clear baud | 18 | 0.32 / 0.45 | 0.35 / 0.48 | 1.80 / 2.38 | 1.86 / 2.94 | 4.64 / 5.55 | 3.79 / 5.28 |
| Paste font | 18 | 1.17 / 1.40 | 1.19 / 1.59 | 4.31 / 5.61 | 3.46 / 4.83 | 4.34 / 5.70 | 3.48 / 4.88 |
| No match | 18 | 0.29 / 0.38 | 0.29 / 0.51 | 2.86 / 3.14 | 2.70 / 3.19 | 2.88 / 3.15 | 2.72 / 3.25 |
| page/serial | 18 | 6.73 / 8.03 | 5.55 / 5.94 | 11.02 / 12.57 | 9.62 / 11.86 | 12.11 / 13.72 | 10.74 / 13.48 |
| page/terminal | 18 | 1.29 / 1.39 | 1.32 / 1.55 | 6.91 / 7.49 | 4.24 / 5.14 | 7.04 / 7.69 | 4.37 / 5.27 |
| again/serial | 18 | 1.02 / 1.25 | 0.98 / 1.05 | 5.42 / 6.77 | 3.49 / 5.35 | 5.46 / 6.79 | 3.51 / 5.87 |
| again/terminal | 18 | 1.25 / 1.57 | 1.19 / 1.45 | 8.66 / 11.45 | 4.15 / 5.18 | 9.49 / 12.33 | 4.30 / 5.41 |

### Session

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 19.94 / 26.03 | 17.84 / 20.63 | 35.61 / 42.95 | 32.65 / 36.37 | 43.97 / 52.72 | 39.30 / 46.31 |
| Visit | 36 | 3.84 / 6.80 | 3.27 / 5.80 | 9.25 / 11.35 | 6.70 / 10.35 | 9.92 / 12.52 | 7.28 / 11.62 |
| Return | 36 | 1.02 / 1.25 | 1.01 / 1.25 | 7.17 / 10.39 | 3.75 / 5.54 | 7.56 / 11.14 | 3.89 / 5.92 |
| Typing | 144 | 0.30 / 0.98 | 0.32 / 1.01 | 2.48 / 3.46 | 2.42 / 4.09 | 2.51 / 6.39 | 2.55 / 8.36 |
| Clear font | 18 | 0.91 / 1.18 | 0.89 / 1.28 | 4.61 / 5.26 | 4.26 / 6.31 | 6.11 / 8.31 | 6.35 / 8.50 |
| Clear baud | 18 | 0.35 / 0.43 | 0.34 / 0.43 | 1.72 / 2.16 | 1.71 / 2.07 | 4.60 / 5.31 | 3.64 / 4.15 |
| Paste font | 18 | 1.02 / 1.22 | 1.06 / 1.35 | 4.29 / 5.18 | 3.24 / 4.25 | 4.31 / 5.20 | 3.31 / 4.35 |
| No match | 18 | 0.27 / 0.34 | 0.28 / 0.38 | 2.82 / 3.45 | 2.82 / 3.02 | 2.83 / 3.46 | 2.85 / 3.03 |
| page/serial | 18 | 6.54 / 7.23 | 5.45 / 6.02 | 10.86 / 12.18 | 9.38 / 10.65 | 11.90 / 13.38 | 10.53 / 11.85 |
| page/terminal | 18 | 1.14 / 1.43 | 1.23 / 1.40 | 6.70 / 7.71 | 4.30 / 4.90 | 6.83 / 7.88 | 4.45 / 5.09 |
| again/serial | 18 | 0.89 / 1.16 | 0.90 / 1.07 | 5.26 / 6.73 | 3.47 / 5.27 | 5.30 / 6.83 | 3.52 / 5.30 |
| again/terminal | 18 | 1.06 / 1.27 | 1.07 / 1.30 | 8.50 / 11.04 | 4.08 / 5.31 | 9.31 / 11.65 | 4.26 / 5.64 |

### Terminal

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 17.87 / 20.29 | 17.22 / 23.62 | 33.17 / 37.90 | 31.39 / 40.63 | 46.59 / 59.01 | 42.74 / 56.08 |
| Visit | 36 | 4.97 / 10.21 | 3.89 / 7.73 | 10.04 / 15.53 | 7.67 / 13.31 | 10.24 / 15.84 | 7.88 / 13.65 |
| Return | 36 | 0.77 / 0.92 | 0.77 / 1.05 | 6.09 / 7.26 | 3.75 / 4.93 | 6.24 / 7.67 | 3.81 / 5.10 |
| Typing | 144 | 0.34 / 1.02 | 0.32 / 1.00 | 2.46 / 6.84 | 2.29 / 4.16 | 2.74 / 7.11 | 2.60 / 5.64 |
| Clear font | 18 | 0.90 / 1.04 | 0.82 / 0.98 | 4.64 / 4.98 | 3.96 / 5.12 | 6.35 / 7.32 | 5.51 / 8.45 |
| Clear baud | 18 | 0.32 / 0.42 | 0.33 / 0.44 | 1.62 / 2.22 | 1.72 / 2.51 | 5.03 / 5.86 | 5.27 / 6.25 |
| Paste font | 18 | 0.80 / 0.96 | 0.79 / 0.95 | 4.00 / 5.47 | 3.05 / 4.71 | 4.02 / 5.52 | 3.15 / 4.75 |
| No match | 18 | 0.27 / 0.39 | 0.28 / 0.31 | 2.88 / 3.33 | 2.94 / 3.56 | 2.96 / 3.36 | 2.95 / 3.98 |
| page/display | 18 | 9.52 / 10.34 | 7.19 / 7.87 | 14.64 / 15.71 | 11.55 / 14.02 | 14.97 / 16.03 | 11.88 / 14.43 |
| page/connection | 18 | 0.64 / 0.77 | 0.63 / 0.83 | 5.69 / 5.97 | 3.90 / 4.44 | 5.72 / 6.03 | 3.91 / 4.53 |
| again/display | 18 | 0.85 / 0.93 | 0.83 / 1.08 | 6.36 / 7.22 | 3.66 / 4.65 | 6.51 / 7.43 | 3.81 / 5.06 |
| again/connection | 18 | 0.62 / 0.72 | 0.62 / 0.78 | 5.68 / 6.94 | 3.80 / 4.91 | 5.72 / 7.85 | 3.82 / 4.93 |

## Additional operations

One sequence per process follows the four cycles. The font popup opens for the
first time here. Filter 1 selects monospaced fonts, 2 proportional and 0 all
fonts. Console and Socket are first visits. Serial returns to the original
draft. Varint activates the second branch and fixed returns to the first.

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| unvisited | 6 | 9.74 / 10.61 | 7.47 / 7.61 | 13.86 / 16.03 | 11.46 / 11.65 | 14.20 / 16.30 | 11.73 / 11.91 |
| firstPopup | 6 | 12.47 / 15.63 | 13.07 / 14.22 | 23.03 / 24.32 | 22.58 / 25.84 | 23.05 / 24.38 | 22.60 / 25.87 |
| secondPopup | 6 | 8.05 / 11.01 | 7.42 / 8.44 | 10.83 / 14.64 | 10.74 / 11.34 | 10.90 / 14.67 | 10.80 / 11.36 |
| filter1 | 6 | 4.60 / 5.90 | 0.25 / 0.27 | 14.01 / 15.25 | 0.94 / 1.00 | 139.42 / 160.07 | 11.47 / 19.56 |
| filter2 | 6 | 0.47 / 0.50 | 0.47 / 0.54 | 0.89 / 0.99 | 0.92 / 0.96 | 0.94 / 1.03 | 0.94 / 1.03 |
| filter0 | 6 | 0.38 / 0.63 | 0.43 / 0.50 | 0.75 / 1.14 | 0.88 / 1.07 | 0.77 / 1.25 | 0.90 / 1.08 |
| edit | 6 | 0.79 / 0.87 | 0.99 / 1.11 | 3.89 / 4.47 | 4.29 / 4.50 | 3.98 / 4.60 | 4.40 / 4.62 |
| reset | 6 | 0.36 / 0.48 | 0.35 / 0.41 | 1.88 / 2.23 | 1.88 / 2.13 | 2.01 / 2.36 | 2.00 / 2.33 |
| apply | 6 | 2.46 / 2.71 | 2.37 / 2.56 | 4.99 / 5.67 | 4.88 / 5.38 | 5.53 / 6.34 | 5.55 / 5.96 |
| close | 6 | 13.09 / 15.21 | 11.76 / 14.52 | 13.09 / 15.21 | 11.76 / 14.52 | 33.87 / 37.53 | 28.16 / 37.23 |
| variant/console | 6 | 7.72 / 8.83 | 6.84 / 7.57 | 13.12 / 15.18 | 12.62 / 15.54 | 13.85 / 15.99 | 13.30 / 16.44 |
| variant/socket | 6 | 5.10 / 6.09 | 3.80 / 4.30 | 9.00 / 10.65 | 8.24 / 10.12 | 9.55 / 11.46 | 8.74 / 10.64 |
| variant/serial | 6 | 0.63 / 0.97 | 0.63 / 0.70 | 3.78 / 4.65 | 3.75 / 4.72 | 3.79 / 4.68 | 3.81 / 4.73 |
| cancel | 6 | 11.78 / 12.68 | 12.90 / 16.89 | 11.78 / 12.68 | 12.90 / 16.89 | 28.31 / 32.56 | 28.09 / 34.06 |
| branch/varint | 6 | 0.70 / 0.73 | 0.70 / 0.81 | 1.90 / 1.92 | 1.94 / 2.17 | 2.27 / 2.34 | 2.31 / 2.60 |
| branch/fixed | 6 | 0.22 / 0.26 | 0.21 / 0.29 | 0.97 / 1.01 | 0.94 / 1.22 | 2.11 / 2.33 | 1.87 / 2.32 |
