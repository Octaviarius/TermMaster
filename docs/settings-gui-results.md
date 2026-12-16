# SET-41. Native settings latency by operation

The [performance report](settings-performance.md#set-41-stage-measurements)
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
| Application (402.0–425.8 → 47.9–53.5) | 6 | 377.33 / 386.39 | 30.70 / 31.33 | 413.58 / 425.40 | 50.20 / 53.31 | 429.15 / 438.40 | 57.22 / 64.99 |
| Workspace (201.3–206.0 → 33.8–39.8) | 6 | 173.20 / 175.05 | 20.08 / 21.25 | 203.86 / 205.62 | 35.66 / 38.96 | 213.67 / 215.22 | 42.55 / 46.63 |
| Session (192.4–222.1 → 33.3–46.0) | 6 | 180.47 / 184.52 | 20.39 / 24.05 | 205.95 / 220.56 | 35.52 / 43.68 | 220.28 / 229.50 | 43.26 / 53.97 |
| Terminal (243.1–262.0 → 37.9–44.3) | 6 | 207.60 / 214.47 | 24.29 / 26.33 | 254.44 / 261.66 | 38.21 / 44.11 | 264.70 / 273.26 | 48.59 / 54.16 |

## Objects per initial dialog

Counts are medians over all cycles. Widgets include descendants. Editors,
forms and models are also counted independently.

| Scope | Models before → after | Forms | Editors | Widgets |
| --- | ---: | ---: | ---: | ---: |
| Application | 7 → 1 | 7 → 1 | 48 → 4 | 710 → 147 |
| Workspace | 5 → 1 | 5 → 1 | 38 → 16 | 501 → 210 |
| Session | 4 → 1 | 4 → 1 | 37 → 16 | 476 → 207 |
| Terminal | 4 → 1 | 4 → 1 | 37 → 8 | 479 → 137 |

## Reopens and interaction

The following tables exclude cycle one. Visit and return cover the first and
second navigation passes, including the last step back to the initial page.
Typing pools the four characters of each of the two words. Individual page
IDs and clear queries appear separately.

### Application

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 190.14 / 201.67 | 17.69 / 19.49 | 225.90 / 234.72 | 33.01 / 35.38 | 241.20 / 249.48 | 39.89 / 45.83 |
| Visit | 90 | 1.73 / 4.62 | 6.65 / 10.37 | 7.51 / 8.73 | 10.50 / 15.89 | 8.36 / 9.54 | 11.54 / 16.25 |
| Return | 90 | 1.48 / 2.87 | 1.35 / 2.79 | 7.08 / 8.73 | 6.96 / 8.44 | 7.22 / 8.82 | 7.09 / 9.21 |
| Typing | 144 | 0.44 / 1.91 | 0.34 / 1.55 | 3.01 / 4.60 | 2.87 / 4.38 | 3.34 / 6.44 | 2.97 / 6.49 |
| Clear font | 18 | 1.24 / 1.32 | 0.92 / 1.01 | 5.28 / 5.51 | 4.75 / 5.11 | 6.84 / 8.02 | 6.32 / 7.14 |
| Clear baud | 18 | 2.93 / 4.08 | 0.35 / 0.40 | 6.17 / 7.84 | 1.81 / 2.08 | 7.20 / 9.28 | 4.53 / 5.07 |
| Paste font | 18 | 1.84 / 2.22 | 1.37 / 1.55 | 4.20 / 5.13 | 4.49 / 5.34 | 4.26 / 5.23 | 4.62 / 5.36 |
| No match | 18 | 0.42 / 0.76 | 0.30 / 0.38 | 2.47 / 3.57 | 2.73 / 3.02 | 2.57 / 3.67 | 2.76 / 3.06 |
| page/terminal | 18 | 2.08 / 2.38 | 10.26 / 12.14 | 7.51 / 8.10 | 15.24 / 18.29 | 8.85 / 9.44 | 15.57 / 19.18 |
| page/serial | 18 | 1.72 / 1.83 | 6.65 / 6.91 | 5.01 / 6.19 | 10.50 / 11.12 | 7.17 / 8.47 | 11.54 / 12.89 |
| page/logging | 18 | 1.65 / 1.79 | 4.80 / 5.21 | 4.55 / 6.37 | 7.84 / 8.40 | 5.80 / 7.70 | 8.04 / 8.62 |
| page/shortcuts | 18 | 4.48 / 4.89 | 8.68 / 9.27 | 8.01 / 8.86 | 14.21 / 15.60 | 9.29 / 10.20 | 14.67 / 16.37 |
| page/appearance | 18 | 1.30 / 1.46 | 1.18 / 1.29 | 8.17 / 8.93 | 8.13 / 10.07 | 8.22 / 8.94 | 8.15 / 10.09 |
| again/terminal | 18 | 1.68 / 1.92 | 1.50 / 1.68 | 7.07 / 7.60 | 6.98 / 7.97 | 7.21 / 7.81 | 7.11 / 8.16 |
| again/serial | 18 | 1.38 / 1.58 | 1.25 / 1.49 | 5.73 / 7.03 | 5.72 / 6.47 | 5.76 / 8.37 | 5.78 / 6.49 |
| again/logging | 18 | 1.42 / 1.63 | 1.28 / 1.52 | 5.65 / 6.48 | 5.89 / 6.67 | 5.77 / 6.61 | 6.02 / 7.20 |
| again/shortcuts | 18 | 2.82 / 3.03 | 2.66 / 2.89 | 7.33 / 8.35 | 7.38 / 8.50 | 7.47 / 8.49 | 7.50 / 9.14 |
| again/appearance | 18 | 1.33 / 1.51 | 1.13 / 1.29 | 8.25 / 9.30 | 8.25 / 9.79 | 8.32 / 9.33 | 8.30 / 9.82 |

### Workspace

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 175.80 / 186.52 | 20.23 / 23.91 | 211.29 / 219.59 | 35.66 / 44.60 | 222.19 / 233.55 | 42.49 / 52.92 |
| Visit | 36 | 1.45 / 1.60 | 3.90 / 7.06 | 6.05 / 7.36 | 9.24 / 11.29 | 6.86 / 7.80 | 9.82 / 12.43 |
| Return | 36 | 1.18 / 1.36 | 1.12 / 1.25 | 6.27 / 7.46 | 7.73 / 9.04 | 6.35 / 7.61 | 8.12 / 10.10 |
| Typing | 144 | 0.40 / 1.30 | 0.29 / 1.12 | 2.52 / 3.51 | 2.45 / 3.32 | 2.68 / 6.61 | 2.51 / 6.69 |
| Clear font | 18 | 1.19 / 1.29 | 0.94 / 1.12 | 5.11 / 5.71 | 4.71 / 5.28 | 6.76 / 7.52 | 6.25 / 6.90 |
| Clear baud | 18 | 2.94 / 4.02 | 0.33 / 0.38 | 5.89 / 7.61 | 1.77 / 2.14 | 6.76 / 8.50 | 4.51 / 5.32 |
| Paste font | 18 | 1.46 / 1.78 | 1.14 / 1.28 | 3.88 / 5.51 | 4.30 / 4.89 | 3.90 / 5.63 | 4.33 / 4.91 |
| No match | 18 | 0.38 / 0.55 | 0.27 / 0.37 | 2.58 / 3.55 | 2.80 / 3.01 | 2.59 / 3.56 | 2.81 / 3.07 |
| page/serial | 18 | 1.50 / 1.58 | 6.67 / 7.13 | 4.93 / 5.57 | 10.77 / 11.37 | 6.84 / 7.68 | 11.86 / 12.61 |
| page/terminal | 18 | 1.28 / 1.62 | 1.27 / 1.43 | 6.75 / 7.80 | 6.80 / 7.77 | 6.90 / 7.98 | 6.96 / 7.90 |
| again/serial | 18 | 1.08 / 1.21 | 0.99 / 1.08 | 5.40 / 5.65 | 5.32 / 7.70 | 5.42 / 5.69 | 5.34 / 7.73 |
| again/terminal | 18 | 1.22 / 1.39 | 1.16 / 1.29 | 6.84 / 7.74 | 8.22 / 9.21 | 7.00 / 7.91 | 9.01 / 10.46 |

### Session

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 170.33 / 189.95 | 19.43 / 21.06 | 193.07 / 229.65 | 33.89 / 41.26 | 211.72 / 240.31 | 40.79 / 50.32 |
| Visit | 36 | 1.33 / 1.47 | 3.75 / 7.01 | 6.34 / 7.33 | 9.44 / 11.68 | 6.80 / 7.69 | 10.22 / 12.71 |
| Return | 36 | 1.05 / 1.25 | 1.02 / 1.30 | 6.14 / 7.23 | 7.60 / 9.44 | 6.26 / 7.59 | 8.36 / 10.64 |
| Typing | 144 | 0.39 / 1.28 | 0.29 / 1.00 | 2.49 / 3.65 | 2.38 / 3.41 | 2.65 / 6.73 | 2.45 / 6.49 |
| Clear font | 18 | 1.19 / 1.48 | 0.91 / 1.06 | 5.14 / 6.25 | 4.64 / 5.48 | 6.73 / 9.02 | 6.15 / 8.98 |
| Clear baud | 18 | 2.91 / 3.86 | 0.34 / 0.45 | 5.87 / 7.32 | 1.75 / 2.05 | 6.70 / 8.16 | 4.59 / 5.15 |
| Paste font | 18 | 1.35 / 1.59 | 1.01 / 1.42 | 3.78 / 4.84 | 4.20 / 5.86 | 3.84 / 5.74 | 4.25 / 5.91 |
| No match | 18 | 0.38 / 0.50 | 0.26 / 0.40 | 2.50 / 2.79 | 2.76 / 3.36 | 2.51 / 2.82 | 2.83 / 3.38 |
| page/serial | 18 | 1.40 / 1.56 | 6.44 / 7.16 | 4.99 / 5.76 | 10.61 / 12.34 | 6.79 / 7.99 | 11.84 / 13.39 |
| page/terminal | 18 | 1.16 / 1.30 | 1.12 / 1.28 | 6.67 / 7.42 | 6.64 / 7.71 | 6.80 / 7.55 | 6.78 / 7.92 |
| again/serial | 18 | 0.92 / 1.06 | 0.86 / 1.07 | 5.29 / 6.06 | 5.25 / 7.48 | 5.34 / 6.08 | 5.29 / 8.35 |
| again/terminal | 18 | 1.10 / 1.31 | 1.05 / 1.40 | 6.53 / 7.43 | 8.35 / 9.78 | 6.67 / 8.01 | 9.13 / 10.63 |

### Terminal

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Reopen | 18 | 200.10 / 219.69 | 17.45 / 19.36 | 250.52 / 268.01 | 31.61 / 36.59 | 260.88 / 284.60 | 40.82 / 50.37 |
| Visit | 36 | 1.12 / 1.49 | 4.98 / 9.65 | 10.03 / 15.18 | 10.51 / 15.00 | 10.42 / 15.69 | 10.69 / 15.64 |
| Return | 36 | 0.86 / 1.17 | 0.78 / 0.94 | 9.71 / 13.36 | 5.93 / 7.35 | 10.32 / 14.82 | 6.06 / 7.46 |
| Typing | 144 | 0.37 / 1.28 | 0.32 / 0.99 | 2.54 / 4.89 | 2.45 / 6.48 | 2.82 / 5.78 | 2.72 / 6.60 |
| Clear font | 18 | 1.27 / 1.42 | 0.89 / 1.11 | 4.97 / 6.07 | 4.52 / 4.99 | 6.43 / 8.10 | 6.14 / 7.19 |
| Clear baud | 18 | 4.19 / 20.83 | 0.30 / 0.36 | 11.22 / 27.95 | 1.68 / 2.48 | 12.42 / 29.15 | 5.03 / 5.78 |
| Paste font | 18 | 1.09 / 1.35 | 0.77 / 0.95 | 3.58 / 3.96 | 3.85 / 4.23 | 3.61 / 4.12 | 3.88 / 4.27 |
| No match | 18 | 0.39 / 0.51 | 0.26 / 0.32 | 2.51 / 3.26 | 2.80 / 3.07 | 2.61 / 3.50 | 2.88 / 3.21 |
| page/display | 18 | 1.35 / 1.52 | 9.37 / 9.81 | 6.75 / 7.83 | 14.36 / 15.24 | 7.46 / 8.86 | 14.81 / 16.23 |
| page/connection | 18 | 0.67 / 0.83 | 0.62 / 0.78 | 12.54 / 15.86 | 5.61 / 6.06 | 12.56 / 16.46 | 5.66 / 6.09 |
| again/display | 18 | 1.02 / 1.21 | 0.80 / 0.99 | 6.64 / 7.84 | 6.19 / 7.26 | 6.89 / 8.36 | 6.32 / 7.41 |
| again/connection | 18 | 0.69 / 0.80 | 0.62 / 0.75 | 12.61 / 14.13 | 5.56 / 6.70 | 12.62 / 15.44 | 5.57 / 6.71 |

## Additional operations

One sequence per process follows the four cycles. The font popup opens for the
first time here. Filter 1 selects monospaced fonts, 2 proportional and 0 all
fonts. Console and Socket are first visits. Serial returns to the original
draft. Varint activates the second branch and fixed returns to the first.

| Operation | N each | Handler before | Handler after | Paint before | Paint after | Settled before | Settled after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| unvisited | 6 | 2.16 / 2.23 | 9.69 / 10.63 | 6.76 / 7.23 | 14.32 / 18.06 | 7.98 / 8.58 | 14.64 / 18.33 |
| firstPopup | 6 | 15.91 / 21.37 | 13.26 / 22.38 | 21.64 / 27.07 | 24.78 / 32.68 | 21.70 / 27.09 | 24.80 / 32.71 |
| secondPopup | 6 | 8.33 / 13.67 | 9.18 / 14.37 | 11.50 / 16.88 | 12.05 / 17.15 | 11.51 / 16.93 | 12.17 / 17.19 |
| filter1 | 6 | 6.16 / 6.76 | 4.45 / 5.05 | 6.57 / 7.27 | 13.77 / 14.35 | 6.58 / 7.30 | 174.90 / 181.96 |
| filter2 | 6 | 163.61 / 183.24 | 0.48 / 0.49 | 164.87 / 184.63 | 0.88 / 0.92 | 165.25 / 185.39 | 0.90 / 0.94 |
| filter0 | 6 | 122.07 / 138.28 | 0.38 / 0.43 | 123.41 / 139.92 | 0.76 / 0.88 | 123.85 / 140.27 | 0.77 / 0.90 |
| edit | 6 | 0.94 / 1.00 | 0.82 / 0.86 | 3.91 / 4.25 | 3.93 / 4.55 | 4.00 / 4.36 | 4.04 / 4.65 |
| reset | 6 | 0.55 / 0.58 | 0.35 / 0.37 | 2.06 / 2.58 | 1.83 / 2.41 | 2.17 / 2.70 | 1.95 / 2.55 |
| apply | 6 | 254.54 / 254.96 | 2.46 / 2.77 | 259.61 / 260.58 | 5.00 / 5.66 | 261.07 / 262.11 | 5.60 / 7.41 |
| close | 6 | 12.76 / 14.18 | 12.32 / 20.92 | 12.76 / 14.18 | 12.32 / 20.92 | 33.28 / 39.25 | 32.81 / 44.08 |
| variant/console | 6 | 2.76 / 3.00 | 7.54 / 8.36 | 7.58 / 8.43 | 12.67 / 14.02 | 15.00 / 17.37 | 13.33 / 14.87 |
| variant/socket | 6 | 1.38 / 1.69 | 4.89 / 5.66 | 5.01 / 6.84 | 8.70 / 9.84 | 5.55 / 7.47 | 9.22 / 10.37 |
| variant/serial | 6 | 0.87 / 1.01 | 0.61 / 0.68 | 7.89 / 8.98 | 3.81 / 4.62 | 7.94 / 9.02 | 3.82 / 4.63 |
| cancel | 6 | 11.72 / 13.85 | 12.01 / 15.42 | 11.72 / 13.85 | 12.01 / 15.42 | 29.51 / 37.03 | 26.98 / 30.11 |
| branch/varint | 6 | 0.49 / 0.51 | 0.73 / 0.81 | 1.50 / 1.63 | 2.04 / 2.11 | 1.63 / 1.78 | 2.48 / 2.56 |
| branch/fixed | 6 | 0.47 / 0.53 | 0.22 / 0.32 | 1.57 / 2.68 | 1.07 / 1.28 | 1.59 / 2.69 | 2.46 / 2.55 |
