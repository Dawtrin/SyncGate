# SYNCGATE — PROCESS THEATER

## UI / UX Specification

> **Project type:** Academic operating-systems visualization / POSIX IPC demonstration
>
> **Primary goal:** Make concurrent processes, semaphores, mutex ownership, critical sections, shared memory, and resource contention visible as a live system performance.

---

## 1. Design concept

### PROCESS THEATER

> **Visualize invisible concurrent processes as a live system performance.**

SyncGate is a single technical interface, not a conventional product dashboard. Its visual language combines:

- OS instrumentation
- Industrial control room
- Experimental data visualization
- Cinematic editorial interface
- Developer tooling

The interface must let a viewer understand the process lifecycle without reading source code:

```text
WAITING
  ↓
SEM_GATE
  ↓
SEM_MUTEX
  ↓
CRITICAL SECTION
  ↓
SHARED MEMORY / RESOURCE WRITE
  ↓
SUCCESS / FAILED
```

The visual center of gravity is process movement and resource contention. A metric is supporting evidence; it is never the primary experience.

---

## 2. Web structure

There is exactly one web interface:

```text
ui/index.html
```

Everything belongs to this single dashboard. The page is a continuous process theater, not a collection of application sections.

Do not create:

- Multiple pages
- Routing
- Dashboard tabs
- Process page
- Race Lab page
- Audit page
- Sidebar navigation
- Complex top navigation

The only persistent header information is the system identity and system state.

---

## 3. Dashboard layout

The desktop composition follows this hierarchy:

```text
┌──────────────────────────────────────────────────────────────────┐
│ SYNCGATE                                           ● SYSTEM ONLINE │
│ PROCESS THEATER / POSIX IPC · SEMAPHORE · SHARED MEMORY            │
├──────────────────────────────────────────────────────────────────┤
│ METRICS                                                           │
│ TICKETS        ACTIVE / GATE       SUCCESS       FAILED     SYNC  │
│ 03 / 05        02 / 03             02            17         ON    │
├──────────────────────────────────────────────────────────────────┤
│ LIVE PROCESS FIELD                                  PROCESS THEATER│
│                                                                    │
│  ○  ○  ●  ○  ◆  ✓  ×  ○  ○  ○                                      │
│  ○  ○  ○  ○  ○  ○  ○  ○  ○  ○                                      │
│  ○  ○  ○  ○  ○  ○  ○  ○  ○  ○                                      │
│                                                                    │
│ WAIT  →  GATE  →  MUTEX  →  CRITICAL  →  RESULT                   │
├──────────────────────────────────────────────────────────────────┤
│ SEM_GATE       SEM_MUTEX       CRITICAL SECTION     SHARED MEMORY │
│ 02 / 03        LOCKED          READ → MODIFY → WRITE /shm_ticket…│
├──────────────────────────────────────────────────────────────────┤
│ RESOURCE / TICKETS LEFT                      LIVE AUDIT STREAM    │
│ ● ● ● ○ ○     03 / 05                         timestamp PID EVENT  │
└──────────────────────────────────────────────────────────────────┘
```

The layout uses one technical grid, thin borders, and deliberate alignment. Avoid a stack of unrelated floating cards.

---

## 4. System header

Display:

```text
SYNCGATE
PROCESS THEATER
POSIX IPC / SEMAPHORE / SHARED MEMORY
● SYSTEM ONLINE
```

The header is concise and instrumental. It must not include a marketing hero, marketing copy, onboarding CTA, or decorative illustration.

Possible live system states:

```text
● SYSTEM ONLINE
○ SYSTEM IDLE
○ WAITING FOR SNAPSHOT
× SNAPSHOT OFFLINE
```

The state comes from the backend snapshot. It must never be shown as online merely to make the screen feel active.

---

## 5. Metrics

The metric strip contains exactly five primary metrics:

```text
TICKETS
ACTIVE / GATE
SUCCESS
FAILED
SYNC STATUS
```

Examples:

```text
03 / 05
02 / 03
02
17
SYNC ON
```

Metrics must be backend-derived. Do not hardcode a number, animate a counter without a data change, or create secondary metrics merely to fill space.

When data is unavailable, render `—`; use `WAITING` or `OFFLINE` only for genuine state descriptions.

---

## 6. Process Theater

### Purpose

The Process Theater is the visual centerpiece and the soul of the product. It represents the active/observed process field as 30 compact process slots:

```text
■ ■ ■ ■ ■ ■ ■ ■ ■ ■
■ ■ ■ ■ ■ ■ ■ ■ ■ ■
■ ■ ■ ■ ■ ■ ■ ■ ■ ■
```

On desktop, use a 10 × 3 grid. On narrow screens it may become a smaller-column grid, but it remains a grid rather than a table.

### Process state language

| Visual | State | Meaning |
| --- | --- | --- |
| `○` Gray | Waiting | Not yet admitted, idle, or not currently observed in a live transition |
| `●` Yellow | Gate | Requesting or holding a counting-semaphore slot |
| `◆` Purple | Critical | Holding the mutex / executing the critical section |
| `✓` Green | Success | Resource operation completed successfully |
| `×` Red | Failed | Resource operation failed, for example out of stock |

PID labels may appear inside a slot only if the backend audit data contains that PID. Unobserved slots must stay neutral; never fabricate PID values such as `4210` merely to populate the grid.

### Process lifecycle

The path is always visibly labelled:

```text
WAITING
   ↓
SEM_GATE
   ↓
SEM_MUTEX
   ↓
CRITICAL SECTION
   ↓
SUCCESS / FAILED
```

The UI should show state transition through a brief, purposeful color/border transition. It must not suggest physical process motion that the backend cannot support.

### State mapping

Where the snapshot contains the current audit vocabulary, render:

```text
ENTER_GATE    → Gate
ACQUIRE_LOCK  → Critical
BOOK_SUCCESS  → Success
OUT_OF_STOCK  → Failed
```

`RELEASE_LOCK` and `EXIT_GATE` are release events, not a reason to invent a new success/failure result. If there is no observable current state, revert to neutral rather than claiming ownership.

---

## 7. Semaphore visualization

### Counting semaphore: SEM_GATE

Represent the counting semaphore as a physical row of permit cells:

```text
SEM_GATE

┌─────┬─────┬─────┐
│ ●   │ ●   │ ○   │
└─────┴─────┴─────┘

02 / 03
AVAILABLE
```

Each cell corresponds to the backend-reported gate capacity. Filled cells correspond to backend-reported active clients. The visual must never show an impossible state such as:

```text
04 / 03
```

State labels:

```text
AVAILABLE
FULL
WAITING FOR DATA
```

Use amber only for acquired/occupied gate capacity. The gate must remain technical and legible—no door illustration, 3D asset, or decorative glow.

### Binary semaphore: SEM_MUTEX

Represent the binary semaphore as a lock state:

```text
SEM_MUTEX

LOCKED
OWNER: P4210
```

or:

```text
SEM_MUTEX

OPEN
OWNER: —
```

Purple represents a real, active critical state only. If the backend does not expose mutex ownership, show `OWNER: —`; do not guess an owner from a stale event.

---

## 8. Critical section and shared-memory core

### Critical section

This region is distinct from an ordinary dashboard card:

```text
CRITICAL SECTION

PROCESSING P4210
READ → MODIFY → WRITE
```

When no process is known to hold the mutex:

```text
CRITICAL SECTION
IDLE
READ → MODIFY → WRITE
```

When active, apply a restrained purple transition/pulse. This animation means mutual exclusion is currently being visualized; it is not ambient decoration.

### Shared memory

Shared memory is the system core, visually denser and more structural than a KPI card:

```text
SHARED MEMORY
/shm_ticket_service

tickets_left       03
active_clients      02
max_active          03
successful_orders   02
failed_orders       17
```

All values come from the JSON snapshot. Do not add fake readers, writers, timestamps, or a “last owner” field if the backend does not provide it.

---

## 9. Resource visualization

Display the ticket resource as both discrete capacity and a clear bar:

```text
RESOURCE
TICKETS LEFT

● ● ● ○ ○                         03 / 05
████████████░░░░░░░░
```

When tickets decrease, animate the width/value transition briefly and clearly:

```text
05 → 04 → 03 → 02 → 01 → 00
```

The resource representation is a visual explanation of shared state, not a retail stock widget.

### Race-condition alert

When the backend reports `tickets_left < 0`, the system is in an observable oversold/corrupted state. Replace the normal resource signal with a high-visibility but still technical alert:

```text
× DATA CORRUPTED / OVER-SOLD
```

The Tickets metric border/value, resource-panel border, and progress indicator turn danger red. The progress indicator fills as a warning rather than implying negative visual capacity. A restrained blink is permitted unless reduced motion is requested.

---

## 10. Live Audit Stream

Use a terminal-like but non-fake stream:

```text
LIVE AUDIT STREAM

12:41:03.221  PID 4210  ENTER_GATE
12:41:03.223  PID 4210  ACQUIRE_LOCK
12:41:03.224  PID 4210  BOOK_SUCCESS
12:41:03.225  PID 4210  RELEASE_LOCK
12:41:03.226  PID 4210  EXIT_GATE
```

Rules:

- Render actual backend events in chronological order.
- Auto-scroll to the newest event only when a new event arrives.
- Use JetBrains Mono.
- Timestamp, PID, and action must remain individually legible.
- Apply signal color only to meaningful event types: gate amber, lock purple, success green, failure red.
- Do not put simulated text, a blinking cursor, shell prompts, or decorative commands into the stream.

---

## 11. Color system

### Background

```text
#080808
#101010
#171717
#1D1D1D
```

### Text

```text
#F4F4F4  Primary
#9A9A9A  Secondary
#5F5F5F  Muted / structural
```

### Signals

```text
Success   #5CFF8A
Warning   #FFC857
Critical  #B58CFF
Danger    #FF5C5C
Info      #8FD3FF
```

Principle:

> **90% monochrome / 10% signal color.**

Signal color communicates state. It must not be used as a general decorative accent.

---

## 12. Typography and geometry

Use **Space Grotesk** for headings, labels, and interface structure.

Use **JetBrains Mono** for:

- PID
- Timestamp
- Semaphore name and value
- Shared-memory path
- Audit event
- State code/value

Geometry is precise and engineered:

```text
Border radius: 0px, 2px, or 4px only
Borders: thin, visible, neutral
Spacing: consistent technical grid
```

Do not use giant rounded cards, 20–30px radius, glass surfaces, or heavy shadows.

---

## 13. Animation and real-time behavior

Animation has to communicate a system transition:

```text
Process waiting
  ↓
Gate slot occupied
  ↓
Mutex / critical state active
  ↓
Resource write
  ↓
Success or failed result
```

Permitted motion:

- A brief state transition on a process slot
- A restrained critical-section pulse while active
- A short ticket-bar/value transition
- A new-row treatment in the audit stream

Do not use:

- Particle backgrounds
- Floating decoration
- Random glow
- Ambient animated gradients
- Motion whose only purpose is to look “alive”

Data flow is:

```text
Backend → JSON Snapshot → JavaScript → UI
```

The UI polls the backend snapshot. It must not compensate for missing data by creating a fabricated simulation.

Respect `prefers-reduced-motion`: state remains readable with animation disabled.

---

## 14. Responsive behavior

Desktop is the main demonstration target:

```text
1600px+  Full Process Theater
1200px   Desktop composition retained
768px    Tablet: secondary regions stack
<768px   Compact visualization and vertical resource flow
```

On narrow viewports, preserve the conceptual sequence:

```text
PROCESS FIELD
↓
SEM_GATE
↓
SEM_MUTEX
↓
CRITICAL SECTION
↓
SHARED MEMORY
↓
EVENT STREAM
```

Do not merely scale down the desktop layout until it is illegible.

---

## 15. Accessibility

Color is never the only state signal:

```text
○ WAITING
● GATE
◆ CRITICAL
✓ SUCCESS
× FAILED
```

Ensure readable contrast, semantic section labels, `aria-live` updates for changing system state, and visible keyboard focus for any future control.

---

## 16. Anti-patterns

```text
DO NOT BUILD:

❌ E-commerce UI
❌ Flash Sale UI
❌ Shopping cart
❌ Product cards
❌ SaaS admin dashboard
❌ Grafana clone
❌ Cyberpunk neon
❌ Gradient background
❌ Glassmorphism
❌ 3D charts
❌ AI robot imagery
❌ Decorative particles
❌ Fake terminal decoration
❌ Fake metrics
❌ Fake PIDs
❌ Multiple dashboard pages
❌ Complex navigation
```

---

## 17. UX priority

```text
1. Technical correctness
2. Data accuracy
3. Process visibility
4. Demonstration clarity
5. Interaction clarity
6. Visual identity
7. Animation
8. Decoration
```

> **DO NOT DECORATE THE SYSTEM. VISUALIZE THE SYSTEM.**

> **The interface is not a dashboard about the system. The interface IS the visual representation of the system.**
