# Emergency Vehicle Dispatch Management System (C)

A menu-driven console application for a city control centre. It receives emergency
requests, ranks them by severity, sends the **nearest free vehicle of the right type**,
raises the priority of requests that wait too long (**aging**), runs on a **simulated
clock**, and can **save and load** its full state.

## Build & run

```sh
make                 # builds ./dispatch and ./test_pq  (C99, -Wall -Wextra -pedantic)
./dispatch           # pending-queue capacity 100 (default)
./dispatch 3         # custom capacity 1..100000 (handy for overflow testing)
make test            # unit tests + scripted menu sessions (outputs in tests/*.out)
```

Without make:
`gcc -std=c99 -o dispatch main.c input.c request.c pqueue.c heap.c leftist.c history.c vehicle.c dispatch.c storage.c benchmark.c`

## Menu

| # | Function |
|---|---|
| 1 | Register request: ID, location, grid (x, y), category. Priority is assigned automatically |
| 2 | Dispatch the highest-priority request that has a suitable free vehicle |
| 3 | Show the next request and the vehicle that would be sent |
| 4 | Show pending requests in priority order (aged ones are marked) |
| 5 | Show dispatch history: times, vehicle and distance |
| 6 | Show the vehicle fleet: status, position, current job |
| 7 | Add a vehicle to the fleet |
| 8 | Advance the simulation clock: finished jobs free their vehicles and aging is applied |
| 9 / 10 | Save to / load from a text file |
| 11 | Show the severity scale and all rules |
| 12 | Benchmark binary heap vs leftist tree |
| 13 | Load sample requests |

## Module layout

| File | Responsibility |
|------|----------------|
| `request.h/.c` | `Request` struct, categories, **severity scale**, category→vehicle mapping, validation, **aging rule**, the priority rule `request_before()` |
| `pqueue.h/.c` | Abstract priority-queue interface: overflow/underflow checks, `pq_reprioritize()` |
| `heap.c` | Binary max-heap (dynamic array, `realloc` doubling, Floyd heapify) |
| `leftist.c` | Leftist tree (`malloc`'d nodes, O(log n) merge, O(n) pairwise rebuild) |
| `vehicle.h/.c` | Fleet as a dynamic array: add, nearest-free search, assign, release |
| `history.h/.c` | Dispatch history as a singly linked list (head/tail pointers) |
| `dispatch.c` + `app.h` | Control-centre operations: register, dispatch, aging, clock, displays |
| `storage.c` | Save/load with all-or-nothing validation |
| `input.h/.c` | Safe `fgets`/`strtol` input that handles EOF and over-long lines |
| `benchmark.h/.c` | Heap vs leftist tree on the same workload |
| `main.c` | Menu and user interaction |
| `tests/` | Unit tests (`test_pq.c`, 150 checks) and scripted sessions |

## Rules

### Severity scale (category → base priority → vehicle)

| Severity | Categories | Vehicle |
|---|---|---|
| **5 CRITICAL** | Cardiac arrest · Structure fire, persons trapped | Ambulance · Fire engine |
| **4 SEVERE** | Major road accident · Hazardous material leak · Severe bleeding / breathing difficulty | Ambulance · Fire engine · Ambulance |
| **3 SERIOUS** | Building fire, nobody trapped · Violent crime in progress | Fire engine · Police car |
| **2 MODERATE** | Minor road accident · Small outdoor fire | Police car · Fire engine |
| **1 LOW** | Non-urgent medical · Animal rescue | Ambulance · Fire engine |

### Priority rule
A request is dispatched before another one if its **priority is higher**. If the priorities are equal, the one with the **earlier arrival number** goes first. Every structure uses the single comparison function `request_before()`, so the rule is applied the same way everywhere.

### Aging rule (prevents starvation)
- The priority rises by 1 for every **15 simulated minutes** a request waits.
- It is capped at **4-SEVERE**. An aged request can therefore never overtake a CRITICAL call, which keeps life-threatening calls first.
- Aging changes the keys inside the structure, so it is applied whenever the clock advances. `pq_reprioritize()` updates every key and then restores the order in O(n):
  - heap: Floyd's heapify;
  - leftist tree: pairwise merging of single-node trees.

### Vehicle rule
- Dispatch takes requests from the top of the queue until it finds one with a **free vehicle of the required type**, and sends the **nearest** such vehicle. Distance is the city-block (Manhattan) distance on a 100 × 100 km grid.
- Higher-priority requests with no suitable free vehicle are put back unchanged, so they stay at the front of the queue.
- Vehicles travel at 1 km/min (60 km/h) and spend 20 minutes on scene.
- When a job finishes, the vehicle becomes available **at the incident location**.

### Simulated clock
Time starts at Day 1, 08:00 and advances only through menu option 8. Simulated time makes aging and vehicle jobs testable and repeatable, which a real clock would not.

## Data-structure choices

| Data | Structure | Why |
|---|---|---|
| Pending requests | **Binary heap** (default) or leftist tree | Insert and extract-max in O(log n), peek in O(1) |
| Vehicles | Dynamic array | Small, fixed maximum (50); finding the nearest free unit needs a full scan anyway (O(V)); good locality |
| History | Singly linked list | Only appended and read in order; unlimited length; O(1) append with a tail pointer |

**Binary heap vs leftist tree.** Both insert and extract in O(log n). The heap is about 3× faster in practice and uses less memory, so it is the recommended default. The leftist tree merges two queues in O(log n) instead of the heap's O(n), so it is better when queues are combined often. One example is a neighbouring district handing over its backlog. Menu option 12 measures this. In one run with 100,000 requests, the heap took 2.2 ms to insert and 10.8 ms to extract, against 8.2 ms and 31.6 ms for the leftist tree. Merging took 1.8 ms on the heap and 0.003 ms on the leftist tree.

## Save file format

The file is plain text with fields separated by `|` (that is why `|` is not allowed in locations):
```
EVDMS 1
CLOCK <minute> <next_seq>
VEHICLE id|type|x|y|status|busy_until|request|dest_x|dest_y
PENDING id|location|category|x|y|seq|received
HISTORY id|location|category|x|y|seq|received|dispatched|vehicle|km|priority
END
```
Loading is **all-or-nothing**. The file is read into a temporary state and every field is validated. It is rejected if it has a bad header, a missing `END`, unknown records, out-of-range values, duplicate IDs or more requests than the queue capacity. In any of those cases the current data is kept unchanged.

## Error handling

| Situation | Handling |
|---|---|
| Pending queue full | `[OVERFLOW]`; registration refused before any input is asked |
| Fleet full (50) | `[OVERFLOW]` |
| Dispatch with an empty queue | `[UNDERFLOW]` |
| No suitable vehicle free | `[NO VEHICLE]` plus a hint (advance the clock or add a vehicle); requests stay queued |
| Invalid ID, location, coordinate, category, type, minutes or menu choice | `[INVALID]` with the reason; nothing is stored |
| Duplicate request or vehicle ID (case-insensitive) | Rejected |
| Missing or corrupt save file | `[ERROR]` with the line number; current data unchanged |
| Out of memory | Reported; a failed `realloc` keeps the old block, and a failed rebuild changes nothing |
| End of input | Clean shutdown, all memory freed |

## Tests

`./test_pq` runs **150 checks, all passing**, against both structures.

| Area | Normal | Boundary | Invalid |
|---|---|---|---|
| Validation | correct IDs and locations | ID of 1 and 15 characters; location of 63; coordinates 0 and 100 | ID of 16 characters, symbols, empty; `\|` or tab in a location; x = −1, y = 101; category 0 or 12 |
| Priority queue | severity order, FIFO ties, peek, merge | capacity 1; filling to capacity; 50 equal priorities | extract/peek on empty; insert past capacity; NULL arguments; bad capacity |
| Aging | 45 min turns LOW into 4 | 14 vs 15 min; cap at SEVERE; CRITICAL unchanged | clock earlier than the receive time |
| Reprioritize | aged requests reordered correctly in both structures | empty queue | NULL queue |
| Fleet | nearest unit chosen; busy units skipped; released at the incident location | released exactly at finish time, not 1 min early; fleet of 50 | duplicate, bad type, bad coordinates; fleet overflow |
| Dispatch | CRITICAL with no ambulance is skipped and the police car is sent | sent once a vehicle is added | empty queue; nothing dispatchable; reused ID |
| Storage | save then load into the other structure gives the same order | empty file | bad header, bad category, truncated file, duplicate IDs, missing file; data unchanged after each |

Scripted sessions are run with `make test`:
- `session_normal.txt`: leftist tree; register, samples, dispatch with a skip, fleet, clock and aging, history, save, load.
- `session_boundary.txt`: capacity 3; empty displays, underflow, fill, overflow, aging at exactly 15 min, the maximum clock step.
- `session_invalid.txt`: every invalid input listed above, a duplicate vehicle ID, a missing file and a corrupt file.

Memory: no errors under `-fsanitize=address,undefined`, and `leaks --atExit` reports **0 leaks**.
