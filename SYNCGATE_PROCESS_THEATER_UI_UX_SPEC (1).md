# SYNCGATE --- PROCESS THEATER

## UI/UX SPECIFICATION

> **Project type:** Academic systems visualization / operating systems
> synchronization\
> **Visual concept:** A cinematic real-time visualization of processes
> competing for shared resources.\
> **Primary goal:** Turn process synchronization concepts into a
> visible, understandable and demonstrable system rather than a
> conventional admin dashboard.

------------------------------------------------------------------------

# 01. PRODUCT VISION

## 1.1 Core idea

**SYNCGATE --- PROCESS THEATER** is a visual control-room interface for
demonstrating multi-process synchronization.

The interface should make the following lifecycle visible:

``` text
PROCESS FIELD
      ↓
SEMAPHORE GATE
      ↓
MUTEX / LOCK
      ↓
CRITICAL SECTION
      ↓
SHARED MEMORY CORE
      ↓
SUCCESS / FAILED
```

The user should be able to visually observe processes entering the
system, waiting for resources, acquiring a semaphore slot, competing for
a mutex, accessing a critical section, modifying shared memory, and
leaving the system.

The UI is not intended to look like a generic monitoring dashboard.

It should feel like an **experimental systems laboratory / process
theater**.

------------------------------------------------------------------------

# 02. DESIGN PRINCIPLES

## 2.1 No generic dashboard

Avoid:

-   Card-heavy admin dashboard layouts
-   Large collections of KPI cards
-   Generic SaaS templates
-   Decorative charts without explanatory value
-   Excessive rounded corners
-   Glassmorphism
-   Gradient backgrounds
-   Neon cyberpunk effects
-   Excessive glow
-   3D illustrations
-   AI/robot imagery

Prefer:

-   Grid
-   Typography
-   Data density
-   Thin borders
-   Process nodes
-   Flow lines
-   State transitions
-   Monospace system information
-   Controlled animation
-   Signal colors only when meaningful

------------------------------------------------------------------------

## 2.2 The UI must explain the algorithm

Every major visual element must have a technical purpose.

Examples:

``` text
SEM_GATE 03 / 05
```

must represent a real counting semaphore state.

``` text
SEM_MUTEX
OWNER: P4212
LOCKED
```

must represent the actual mutex owner.

``` text
SHARED MEMORY
VALUE: 03
```

must represent the actual shared variable/state.

The interface must never show fake numbers simply for visual decoration.

------------------------------------------------------------------------

# 03. VISUAL IDENTITY

## 3.1 Color system

### Background

``` text
#080808
```

Primary background should be nearly black.

### Primary text

``` text
#F5F5F5
```

Used for:

-   Main headings
-   Important values
-   Process IDs
-   Main labels
-   Active system state

### Secondary text

``` text
#858585
```

Used for:

-   Metadata
-   Descriptions
-   Timestamps
-   Supporting labels
-   Secondary system information

### Grid / border

``` text
#242424
```

Used for:

-   Section boundaries
-   Grid lines
-   Panels
-   Dividers
-   Technical framing

### Signal colors

Only use colors when they communicate state.

``` text
GREEN   = SUCCESS
AMBER   = WAITING / SEMAPHORE
PURPLE  = CRITICAL SECTION / ACTIVE RESOURCE
RED     = FAILURE / RACE CONDITION
```

Color should occupy a small percentage of the interface.

The majority of the screen remains black and white.

------------------------------------------------------------------------

# 04. TYPOGRAPHY

## 4.1 Primary UI font

Preferred:

``` text
Space Grotesk
```

Alternative:

``` text
IBM Plex Sans
```

Use for:

-   Headings
-   Navigation
-   Section titles
-   Descriptions
-   Labels

------------------------------------------------------------------------

## 4.2 System font

Preferred:

``` text
JetBrains Mono
```

Use for:

-   PID
-   Semaphore values
-   Mutex state
-   Logs
-   Event timestamps
-   Function names
-   System state
-   Shared memory values

Example:

``` text
PID 4210
SEM_WAIT()
SHM_ATTACH
LOCKED
OWNER: P4212
```

------------------------------------------------------------------------

# 05. GLOBAL LAYOUT

The application should behave like a technical control room.

Recommended desktop layout:

``` text
┌───────────────────────────────────────────────────────────────────────┐
│ SYNCGATE                         SYSTEM / 01              ● LIVE      │
├───────────────────────────────────────────────────────────────────────┤
│                                                                       │
│  PROCESS FIELD                         RESOURCE CORE                  │
│                                                                       │
│  ○ P4210       ○ P4211                  SEM_GATE                      │
│  ○ P4212       ○ P4213                  ┌───────────────┐             │
│  ○ P4214       ○ P4215                  │ ● │ ● │   │   │             │
│  ○ P4216       ○ P4217                  └───────────────┘             │
│                                             02 / 03                    │
│                                                                       │
│                     ─────────────►  SEM_MUTEX                        │
│                                         LOCKED                        │
│                                         P4212                         │
│                                            │                          │
│                                            ▼                          │
│                                    CRITICAL SECTION                  │
│                                            │                          │
│                                            ▼                          │
│                                  SHARED MEMORY CORE                  │
│                                                                       │
├───────────────────────────────────────────────────────────────────────┤
│ EVENT STREAM                                      SYSTEM STATUS       │
└───────────────────────────────────────────────────────────────────────┘
```

The exact implementation can use responsive CSS/grid, but the conceptual
hierarchy must remain.

------------------------------------------------------------------------

# 06. HERO SCREEN

## 6.1 Hero philosophy

The first screen must NOT open with ten dashboard cards.

The user should immediately understand:

> "This application visualizes processes competing for shared
> resources."

Hero hierarchy:

``` text
SYNC
GATE

MULTI-PROCESS
RESOURCE
CONTROL
```

Secondary text:

``` text
POSIX IPC / MULTI-PROCESS RESOURCE SYNCHRONIZATION
```

System indicator:

``` text
SYSTEM / 01
● LIVE
```

------------------------------------------------------------------------

## 6.2 Hero process diagram

Primary visual:

``` text
                 ┌───────────────┐
                 │   SEM_GATE    │
                 │               │
                 │    02 / 03    │
                 └───────┬───────┘
                         │
       ● ● ●             │             ○ ○ ○ ○
      PROCESS             │             WAITING
        POOL              │
                          ▼
                     ┌─────────┐
                     │ MUTEX   │
                     │  LOCK   │
                     └────┬────┘
                          │
                          ▼
                   SHARED MEMORY
```

Processes should physically move through this structure.

------------------------------------------------------------------------

# 07. PROCESS FIELD

## 7.1 Purpose

The Process Field is the visual heart of the application.

It represents all currently active processes.

Do not render processes as ordinary rows in a table unless a secondary
technical view is needed.

------------------------------------------------------------------------

## 7.2 Process node states

Every process has a compact visual representation.

### WAITING

``` text
○ P4210
```

Meaning:

``` text
WAITING
```

Visual:

-   Hollow circle
-   Secondary text
-   Low visual priority

------------------------------------------------------------------------

### ENTERING GATE

``` text
◉ P4210
```

Meaning:

``` text
REQUESTING SEMAPHORE
```

Visual:

-   Active circle
-   Amber signal
-   Short movement animation

------------------------------------------------------------------------

### HOLDING MUTEX

``` text
◆ P4212
```

Meaning:

``` text
MUTEX OWNER
```

Visual:

-   Diamond
-   Purple signal
-   Stronger emphasis

------------------------------------------------------------------------

### SUCCESS

``` text
✓ P4212
```

Meaning:

``` text
RESOURCE ACCESS SUCCESSFUL
```

Visual:

-   Green signal
-   Brief success animation
-   Then process returns to pool or exits

------------------------------------------------------------------------

### FAILURE

``` text
× P4213
```

Meaning:

``` text
RESOURCE ACCESS FAILED
```

Visual:

-   Red signal
-   Brief warning animation
-   Event logged

------------------------------------------------------------------------

# 08. PROCESS ANIMATION

Processes should move through states rather than simply changing text.

Expected path:

``` text
WAITING
   ↓
GATE
   ↓
MUTEX
   ↓
CRITICAL
   ↓
SHARED MEMORY
   ↓
SUCCESS / FAILED
```

Example:

``` text
○ P4214
      │
      │ request
      ▼
◉ P4214
      │
      │ semaphore acquired
      ▼
◆ P4214
      │
      │ mutex acquired
      ▼
[ CRITICAL ]
      │
      ▼
[ SHARED MEMORY ]
      │
      ▼
✓ P4214
```

Animation should be subtle and functional.

Do not use excessive motion.

------------------------------------------------------------------------

# 09. SEMAPHORE GATE

## 9.1 Concept

The counting semaphore becomes a physical gate.

Instead of displaying only:

``` text
2 / 3
```

visualize the available permits.

Example:

``` text
SEM_GATE

╔═════╦═════╦═════╗
║ ●   ║ ●   ║     ║
╚═════╩═════╩═════╝

02 / 03
AVAILABLE
```

------------------------------------------------------------------------

## 9.2 Gate states

### Available

``` text
● ● ○
```

### Full

``` text
● ● ●
```

System label:

``` text
FULL
```

### Process waiting

``` text
P4214 ─────────────► WAIT
```

------------------------------------------------------------------------

## 9.3 Semaphore behavior

For counting semaphore with capacity 3:

``` text
P1 → acquire
P2 → acquire
P3 → acquire

GATE = FULL

P4 → WAITING
```

When P1 releases:

``` text
P1 → release

GATE = 02 / 03

P4 → acquire
```

The UI must update the gate in real time.

------------------------------------------------------------------------

# 10. MUTEX LOCK

## 10.1 Concept

Binary semaphore / mutex should be represented as a lock mechanism.

``` text
             SEM_MUTEX

                ╔══════╗
                ║ LOCK ║
                ╚══════╝
                    │
               OWNER: P4212
                    │
                    ▼
             CRITICAL SECTION
```

------------------------------------------------------------------------

## 10.2 LOCKED

``` text
SEM_MUTEX

LOCKED

OWNER: P4212
```

Purple signal.

------------------------------------------------------------------------

## 10.3 OPEN

``` text
SEM_MUTEX

OPEN

OWNER: NONE
```

Neutral white/gray.

------------------------------------------------------------------------

## 10.4 Waiting process

When another process arrives:

``` text
P4213
   │
   └────► WAITING FOR LOCK
```

The event should also appear in the event stream:

``` text
14:02:17  P4213  MUTEX_WAIT
14:02:18  P4212  MUTEX_ACQUIRE
14:02:19  P4212  CRITICAL_ENTER
```

------------------------------------------------------------------------

# 11. CRITICAL SECTION

Critical Section should be visually distinct but not implemented as a
conventional card.

Recommended representation:

``` text
┌────────────────────────────────────────┐
│             CRITICAL SECTION           │
│                                        │
│             OWNER: P4212               │
│                                        │
│              PROCESSING                │
│                                        │
└────────────────────────────────────────┘
```

Purple should be used only for the active state.

When empty:

``` text
CRITICAL SECTION
IDLE
```

------------------------------------------------------------------------

# 12. SHARED MEMORY CORE

## 12.1 Concept

Shared Memory is the central resource state.

Do not represent it as a generic KPI card.

Use a central "core" or technical data chamber.

``` text
                 SHARED MEMORY

              ┌─────────────────┐
              │   SYSTEM STATE  │
              │                 │
              │   03 TICKETS    │
              │   02 ACTIVE     │
              │   05 SUCCESS    │
              │   25 FAILED     │
              │                 │
              └─────────────────┘
                       ▲
                       │
            ───────────┼───────────
           /           │           \
        P4210        P4211        P4212
```

------------------------------------------------------------------------

## 12.2 Shared state

Example:

``` text
RESOURCE: TICKET_POOL

VALUE
03

READERS
02

WRITERS
01

LAST OWNER
P4212
```

The displayed state must come from the actual synchronization
simulation.

------------------------------------------------------------------------

# 13. CONNECTION LINES

Connections are part of the visualization.

They represent:

-   Process request
-   Resource acquisition
-   Ownership
-   Shared memory access
-   Release
-   Failure

Lines should be thin.

Default:

``` text
#242424
```

Active connections:

``` text
white / signal color
```

Avoid glowing neon paths.

------------------------------------------------------------------------

# 14. TOP NAVIGATION

Minimal navigation.

Recommended:

``` text
[ SYNCGATE ]

THEATER
RACE LAB
PROCESSES
RESOURCES
EVENTS

                         ● LIVE
```

Alternative compact navigation:

``` text
PROCESS
SEMAPHORE
MUTEX
SHARED MEMORY
RACE LAB
```

Navigation must not look like a standard SaaS sidebar.

------------------------------------------------------------------------

# 15. SYSTEM STATUS

Persistent system indicator:

``` text
SYSTEM / 01
● LIVE
```

Possible states:

``` text
● LIVE
○ IDLE
◐ SIMULATION
× ERROR
```

------------------------------------------------------------------------

# 16. EVENT STREAM

A compact event stream should appear at the bottom or side.

Example:

``` text
EVENT STREAM

14:02:17   P4210   SEM_WAIT()
14:02:18   P4212   SEM_ACQUIRE
14:02:19   P4212   MUTEX_LOCK
14:02:20   P4212   CRITICAL_ENTER
14:02:21   P4212   SHM_WRITE
14:02:22   P4212   MUTEX_RELEASE
14:02:22   P4210   SEM_ACQUIRE
```

Use JetBrains Mono.

Events should be generated from actual system actions.

------------------------------------------------------------------------

# 17. RACE LAB

## 17.1 Purpose

RACE LAB is the main demonstration mode.

It should allow the user to compare synchronized and unsynchronized
execution.

Primary control:

``` text
SYNC ON
```

Toggle:

``` text
SYNC OFF
```

------------------------------------------------------------------------

# 18. RACE LAB --- SYNC ON

Visualization:

``` text
P1 ──► LOCK ──► WRITE
P2 ───────────► WAIT
P3 ───────────► WAIT
```

Shared state:

``` text
EXPECTED
5 → 4 → 3 → 2 → 1 → 0

ACTUAL
5 → 4 → 3 → 2 → 1 → 0
```

Status:

``` text
✓ SYNCHRONIZED
```

------------------------------------------------------------------------

# 19. RACE LAB --- SYNC OFF

Visualization:

``` text
P1 ───────► READ 5 ─────► WRITE 4
P2 ───────► READ 5 ─────► WRITE 4
P3 ───────► READ 5 ─────► WRITE 4
```

Result:

``` text
⚠ RACE CONDITION
```

Expected:

``` text
5 → 4 → 3 → 2 → 1 → 0
```

Actual:

``` text
5 → 4 → 4 → 3 → ...
```

The discrepancy should be visually obvious.

------------------------------------------------------------------------

# 20. RACE LAB CONTROLS

Recommended controls:

``` text
[ SYNC ON / OFF ]

[ START ]
[ PAUSE ]
[ RESET ]

SPEED
──────●────────
```

Optional:

``` text
PROCESS COUNT
[ 03 ]

RESOURCE COUNT
[ 03 ]

DELAY
[ 500 ms ]
```

Controls should remain technical and compact.

------------------------------------------------------------------------

# 21. PROCESS INSPECTOR

Selecting a process opens a technical inspection area.

Example:

``` text
PROCESS / P4212

PID
4212

STATE
CRITICAL

SEM_GATE
ACQUIRED

MUTEX
OWNER

RESOURCE
TICKET_POOL

OPERATION
WRITE

STARTED
14:02:18

DURATION
420 ms
```

------------------------------------------------------------------------

# 22. RESOURCE INSPECTOR

Selecting a resource:

``` text
RESOURCE / TICKET_POOL

TYPE
SHARED MEMORY

CAPACITY
05

CURRENT VALUE
03

LOCK
P4212

READERS
02

WRITER
01

STATUS
LOCKED
```

------------------------------------------------------------------------

# 23. PROCESS TABLE --- SECONDARY VIEW

A table may still exist, but it must be secondary.

Example:

``` text
PID     STATE        SEM       MUTEX       OPERATION
4210    WAITING      WAIT      —           READ
4211    WAITING      WAIT      —           READ
4212    CRITICAL     OK        OWNER       WRITE
4213    SUCCESS      OK        —           READ
```

The main experience remains visual.

------------------------------------------------------------------------

# 24. RESPONSIVE DESIGN

## Desktop

Primary target:

``` text
1440 × 900
```

Secondary:

``` text
1920 × 1080
1366 × 768
```

Desktop should display the complete theater.

------------------------------------------------------------------------

## Tablet

Collapse secondary information.

Keep:

``` text
PROCESS FIELD
↓
SEM_GATE
↓
MUTEX
↓
SHARED MEMORY
```

Event stream can move below the main visualization.

------------------------------------------------------------------------

## Mobile

The application becomes a vertical process theater:

``` text
PROCESS FIELD

↓

SEM_GATE

↓

MUTEX

↓

CRITICAL SECTION

↓

SHARED MEMORY

↓

EVENT STREAM
```

Do not simply shrink the desktop layout.

------------------------------------------------------------------------

# 25. GRID SYSTEM

Use a strict technical grid.

Recommended:

``` text
8px base unit
```

Spacing:

``` text
8
16
24
32
48
64
```

Avoid arbitrary spacing.

Borders should generally be:

``` text
1px
```

Important framing may use:

``` text
2px
```

------------------------------------------------------------------------

# 26. BORDER LANGUAGE

Use technical framing inspired by the provided visual references.

Examples:

``` text
┌─────────────────────────────┐
│ PROCESS FIELD               │
│                             │
│ ○ P4210    ○ P4211          │
│                             │
└─────────────────────────────┘
```

Optional corner details:

``` text
┌─────────────────────────────┐
│                             │
│                             │
└─────────────────────────────┘
```

Corners can contain small technical marks.

Do not overuse decorative brackets.

------------------------------------------------------------------------

# 27. MICRO-INTERACTIONS

Animations must communicate state changes.

### Process enters gate

``` text
WAITING → GATE
```

Short horizontal movement.

### Semaphore acquired

Permit indicator changes:

``` text
○ → ●
```

### Mutex acquired

``` text
OPEN → LOCKED
```

### Critical section

Purple state activates.

### Shared memory write

Value briefly changes emphasis.

### Success

``` text
✓
```

briefly appears.

### Failure

``` text
×
```

briefly appears with red signal.

------------------------------------------------------------------------

# 28. MOTION PRINCIPLES

Animation should feel like a real-time system.

Recommended:

``` text
150–250 ms
```

for micro interactions.

``` text
300–600 ms
```

for process transitions.

Avoid:

-   Bounce
-   Elastic animation
-   Oversized zoom
-   Continuous glowing
-   Decorative floating
-   Excessive particle effects

The motion must be procedural, not ornamental.

------------------------------------------------------------------------

# 29. DATA MODEL FOR VISUALIZATION

The UI should be driven by actual simulation state.

Recommended process object:

``` text
Process
├── pid
├── state
├── semaphoreState
├── mutexState
├── operation
├── resourceId
├── startTime
├── duration
└── result
```

Process states:

``` text
WAITING
GATE_REQUEST
GATE_ACQUIRED
MUTEX_WAIT
MUTEX_ACQUIRED
CRITICAL
SHARED_MEMORY
SUCCESS
FAILED
```

------------------------------------------------------------------------

# 30. SEMAPHORE STATE MODEL

``` text
Semaphore
├── name
├── capacity
├── available
├── waitingProcesses[]
└── holders[]
```

Example:

``` text
SEM_GATE
capacity = 3
available = 2
holders = [P4210]
waiting = [P4214, P4215]
```

------------------------------------------------------------------------

# 31. MUTEX STATE MODEL

``` text
Mutex
├── name
├── locked
├── owner
└── waitingProcesses[]
```

Example:

``` text
SEM_MUTEX
locked = true
owner = P4212
waiting = [P4213, P4214]
```

------------------------------------------------------------------------

# 32. SHARED MEMORY STATE MODEL

``` text
SharedMemory
├── resourceId
├── value
├── readers[]
├── writer
├── lastOperation
└── lastModifiedBy
```

------------------------------------------------------------------------

# 33. EVENT MODEL

``` text
Event
├── timestamp
├── pid
├── type
├── resource
├── message
└── severity
```

Event types:

``` text
PROCESS_CREATED
SEM_WAIT
SEM_ACQUIRE
SEM_RELEASE
MUTEX_WAIT
MUTEX_ACQUIRE
MUTEX_RELEASE
CRITICAL_ENTER
CRITICAL_EXIT
SHM_READ
SHM_WRITE
SUCCESS
FAILURE
RACE_DETECTED
```

------------------------------------------------------------------------

# 34. DEMO SCENARIO

A complete classroom demonstration should be possible in approximately
2--5 minutes.

## Scenario A --- Counting Semaphore

Initial:

``` text
SEM_GATE
03 / 03
```

Create:

``` text
P4210
P4211
P4212
P4213
```

Result:

``` text
P4210 → GATE
P4211 → GATE
P4212 → GATE

GATE = FULL

P4213 → WAITING
```

Release:

``` text
P4210 → RELEASE

P4213 → GATE
```

This visually demonstrates counting semaphore behavior.

------------------------------------------------------------------------

# 35. DEMO SCENARIO --- MUTEX

Initial:

``` text
SEM_MUTEX
OPEN
```

P4212 arrives:

``` text
P4212 → LOCK
```

UI:

``` text
LOCKED
OWNER: P4212
```

P4213 arrives:

``` text
P4213 → WAITING FOR LOCK
```

P4212 finishes:

``` text
P4212 → RELEASE
```

P4213 acquires:

``` text
P4213 → LOCK
```

------------------------------------------------------------------------

# 36. DEMO SCENARIO --- RACE CONDITION

Start:

``` text
SHARED VALUE = 5
```

Turn synchronization OFF.

Run:

``` text
P1 READ 5
P2 READ 5
P3 READ 5
```

Then:

``` text
P1 WRITE 4
P2 WRITE 4
P3 WRITE 4
```

Expected:

``` text
2
```

Actual:

``` text
4
```

Display:

``` text
⚠ RACE CONDITION DETECTED
```

This should be one of the strongest presentation moments.

------------------------------------------------------------------------

# 37. ERROR / FAILURE STATES

Failure must be understandable.

Examples:

``` text
× MUTEX TIMEOUT
```

``` text
× RESOURCE UNAVAILABLE
```

``` text
× PROCESS TERMINATED
```

``` text
⚠ RACE CONDITION
```

Do not show generic:

``` text
Something went wrong
```

Use technical messages.

------------------------------------------------------------------------

# 38. ACCESSIBILITY

Signal color must not be the only indication.

Examples:

Success:

``` text
✓ SUCCESS
```

not only green.

Waiting:

``` text
◐ WAITING
```

not only amber.

Failure:

``` text
× FAILED
```

not only red.

Critical:

``` text
◆ CRITICAL
```

not only purple.

------------------------------------------------------------------------

# 39. EMPTY STATES

Example:

``` text
PROCESS FIELD

NO ACTIVE PROCESSES

[ CREATE PROCESS ]
```

Semaphore:

``` text
SEM_GATE

NO HOLDERS

03 / 03 AVAILABLE
```

Mutex:

``` text
SEM_MUTEX

OPEN
OWNER: NONE
```

Shared memory:

``` text
SHARED MEMORY

VALUE
00

STATUS
IDLE
```

------------------------------------------------------------------------

# 40. LOADING STATE

Avoid generic circular spinners.

Prefer technical state:

``` text
INITIALIZING SYSTEM
───────────────░░░░░░
```

or:

``` text
BOOT / SYNCGATE
LOADING PROCESS ENGINE
```

------------------------------------------------------------------------

# 41. TECHNICAL LANGUAGE

Primary interface language should be concise technical English.

Examples:

``` text
PROCESS FIELD
RESOURCE CORE
SEM_GATE
SEM_MUTEX
CRITICAL SECTION
SHARED MEMORY
EVENT STREAM
RACE LAB
SYSTEM STATE
PROCESS INSPECTOR
RESOURCE INSPECTOR
```

Supporting explanations can use Vietnamese if required by the academic
context.

------------------------------------------------------------------------

# 42. VISUAL HIERARCHY

Priority:

``` text
1. PROCESS MOVEMENT
2. RESOURCE CONTENTION
3. SEMAPHORE STATE
4. MUTEX STATE
5. CRITICAL SECTION
6. SHARED MEMORY
7. EVENT STREAM
8. SECONDARY METRICS
```

Do not allow secondary metrics to visually overpower process behavior.

------------------------------------------------------------------------

# 43. WHAT NOT TO BUILD

Do NOT create a page dominated by:

``` text
[ 1.2K PROCESSES ]
[ 3.7K EVENTS ]
[ 98% CPU ]
[ 72% MEMORY ]
[ 42 SUCCESS ]
[ 12 FAILED ]
```

with many charts.

That would turn the project into a conventional monitoring dashboard.

Instead, the central question must always be:

> **"Where are the processes, and who currently owns the resource?"**

------------------------------------------------------------------------

# 44. DESIGN REFERENCE DIRECTION

The provided visual references suggest the following characteristics:

-   Black technical interface
-   Dense system information
-   Thin white framing
-   Experimental editorial composition
-   Monospace metadata
-   Large numerical typography
-   Technical diagrams
-   Controlled information density
-   Minimal signal colors
-   System-monitor / control-room atmosphere

SYNCGATE should take these characteristics as inspiration while making
the process synchronization visualization the central design language.

Do not copy the references literally.

------------------------------------------------------------------------

# 45. COMPONENT INVENTORY

Required components:

``` text
AppShell
TopNavigation
SystemStatus
ProcessField
ProcessNode
ProcessPath
SemaphoreGate
SemaphorePermit
MutexLock
CriticalSection
SharedMemoryCore
ResourceConnector
EventStream
ProcessInspector
ResourceInspector
RaceLab
SimulationControls
StateBadge
TechnicalLabel
MetricReadout
```

------------------------------------------------------------------------

# 46. COMPONENT RULES

## ProcessNode

Props:

``` text
pid
state
position
selected
operation
```

States:

``` text
waiting
gate
mutex
critical
success
failed
```

------------------------------------------------------------------------

## SemaphoreGate

Props:

``` text
name
capacity
available
holders
waiting
```

------------------------------------------------------------------------

## MutexLock

Props:

``` text
name
locked
owner
waiting
```

------------------------------------------------------------------------

## SharedMemoryCore

Props:

``` text
resource
value
readers
writer
status
```

------------------------------------------------------------------------

## EventStream

Props:

``` text
events[]
maxVisible
autoScroll
```

------------------------------------------------------------------------

# 47. INTERACTION RULES

Clicking a process:

``` text
ProcessNode
      ↓
ProcessInspector
```

Clicking semaphore:

``` text
SemaphoreGate
      ↓
SemaphoreInspector
```

Clicking mutex:

``` text
MutexLock
      ↓
MutexInspector
```

Clicking shared memory:

``` text
SharedMemoryCore
      ↓
ResourceInspector
```

Clicking an event:

``` text
Event
 ↓
Highlight related process/resource
```

------------------------------------------------------------------------

# 48. HIGHLIGHT MODE

When P4212 is selected:

``` text
P4212
  │
  ├── SEM_GATE
  │
  ├── SEM_MUTEX
  │
  ├── CRITICAL SECTION
  │
  └── SHARED MEMORY
```

All related connections become highlighted.

Other processes become slightly subdued.

This creates a clear explanation of resource ownership.

------------------------------------------------------------------------

# 49. SYSTEM TIMELINE

Optional horizontal timeline:

``` text
14:02:17       14:02:18       14:02:19       14:02:20

P4210     WAIT ───────► GATE
P4211     WAIT ───────────────────────► GATE
P4212             LOCK ─────► CRITICAL
P4213     WAIT ─────────────────────────────► SUCCESS
```

This can be especially useful during demonstrations.

------------------------------------------------------------------------

# 50. PERFORMANCE REQUIREMENTS

Animation must remain smooth with at least:

``` text
30 processes
```

Preferred:

``` text
60 FPS
```

The visual layer must not block synchronization logic.

Simulation state and rendering state should be separated.

Recommended architecture:

``` text
SIMULATION ENGINE
       ↓
STATE STORE
       ↓
EVENT BUS
       ↓
VISUALIZATION
```

------------------------------------------------------------------------

# 51. SEPARATION OF CONCERNS

Do not place synchronization logic directly inside UI components.

Bad:

``` text
ProcessNode
    ↓
acquireMutex()
    ↓
modifySharedMemory()
```

Preferred:

``` text
ProcessNode
    ↓
dispatch event
    ↓
Simulation Engine
    ↓
update state
    ↓
Visualization re-renders
```

------------------------------------------------------------------------

# 52. STATE TRANSITION ENGINE

Recommended state machine:

``` text
CREATED
   ↓
WAITING
   ↓
GATE_REQUEST
   ↓
GATE_ACQUIRED
   ↓
MUTEX_WAIT
   ↓
MUTEX_ACQUIRED
   ↓
CRITICAL
   ↓
SHM_READ / SHM_WRITE
   ↓
MUTEX_RELEASE
   ↓
SEM_RELEASE
   ↓
SUCCESS
```

Failure branches:

``` text
MUTEX_WAIT
   ↓
TIMEOUT
   ↓
FAILED
```

Race mode:

``` text
SHM_READ
   ↓
CONCURRENT WRITE
   ↓
RACE_DETECTED
```

------------------------------------------------------------------------

# 53. EVENT-DRIVEN ANIMATION

Every important system transition should produce an event.

Example:

``` text
MUTEX_ACQUIRED
```

causes:

1.  Mutex state changes.
2.  Owner changes.
3.  Process changes to MUTEX_ACQUIRED.
4.  Connection activates.
5.  Event appears in Event Stream.
6.  UI animation starts.

This keeps the visualization synchronized with the simulation.

------------------------------------------------------------------------

# 54. VISUAL STATES SUMMARY

  System state    Symbol   Signal
  --------------- -------- -------------
  Waiting         ○        Amber
  Gate acquired   ◉        Amber
  Mutex owner     ◆        Purple
  Critical        ◆        Purple
  Success         ✓        Green
  Failed          ×        Red
  Idle            ○        Gray
  Live            ●        White/Green
  Race            ⚠        Red

------------------------------------------------------------------------

# 55. MAIN SCREEN FINAL COMPOSITION

Recommended final composition:

``` text
┌────────────────────────────────────────────────────────────────────────────┐
│ SYNCGATE                    PROCESS THEATER              ● LIVE            │
│ SYSTEM / 01       MULTI-PROCESS RESOURCE CONTROL                          │
├────────────────────────────────────────────────────────────────────────────┤
│                                                                            │
│ PROCESS FIELD                         RESOURCE CORE                        │
│                                                                            │
│ ○ P4210       ○ P4211                  SEM_GATE                            │
│ ○ P4212       ◉ P4213                  ┌────┬────┬────┐                    │
│ ○ P4214       ○ P4215                  │ ●  │ ●  │    │                    │
│ ○ P4216       ○ P4217                  └────┴────┴────┘                    │
│                                         02 / 03                            │
│                                                                            │
│              ─────────────────────► SEM_MUTEX                             │
│                                      LOCKED                                │
│                                      OWNER: P4213                          │
│                                           │                                │
│                                           ▼                                │
│                                   CRITICAL SECTION                         │
│                                           │                                │
│                                           ▼                                │
│                                 SHARED MEMORY CORE                         │
│                                                                            │
│                                 VALUE: 03                                 │
│                                 WRITER: P4213                              │
│                                                                            │
├────────────────────────────────────────────────────────────────────────────┤
│ EVENT STREAM                                                               │
│ 14:02:17 P4213 SEM_ACQUIRE     14:02:18 P4213 MUTEX_LOCK                   │
│ 14:02:19 P4213 CRITICAL_ENTER  14:02:20 P4213 SHM_WRITE                    │
└────────────────────────────────────────────────────────────────────────────┘
```

------------------------------------------------------------------------

# 56. RACE LAB FINAL COMPOSITION

``` text
┌────────────────────────────────────────────────────────────────────────────┐
│ RACE LAB                                             SYNC [ ON ]           │
├────────────────────────────────────────────────────────────────────────────┤
│                                                                            │
│ P1 ───────────────► LOCK ─────────► WRITE                                 │
│ P2 ───────────────────────────────► WAIT                                  │
│ P3 ───────────────────────────────► WAIT                                  │
│                                                                            │
│ EXPECTED                       ACTUAL                                     │
│ 5 → 4 → 3 → 2 → 1 → 0          5 → 4 → 4 → 3 → ...                       │
│                                                                            │
│ ✓ SYNCHRONIZED                  STATUS                                    │
│                                 SAFE                                      │
│                                                                            │
├────────────────────────────────────────────────────────────────────────────┤
│ [ START ]   [ PAUSE ]   [ RESET ]                     SPEED ───●────       │
└────────────────────────────────────────────────────────────────────────────┘
```

When synchronization is OFF:

``` text
⚠ RACE CONDITION
```

must become the dominant system message.

------------------------------------------------------------------------

# 57. IMPLEMENTATION PRIORITY

## P0 --- Mandatory

Implement first:

``` text
Process Field
Process Nodes
Semaphore Gate
Mutex Lock
Critical Section
Shared Memory Core
Process movement
Actual state transitions
Event Stream
```

------------------------------------------------------------------------

## P1 --- Important

Then:

``` text
Race Lab
Process Inspector
Resource Inspector
Timeline
Selection highlighting
Simulation controls
```

------------------------------------------------------------------------

## P2 --- Enhancement

Finally:

``` text
Advanced filters
Playback controls
Event replay
Simulation presets
Performance statistics
Export logs
```

------------------------------------------------------------------------

# 58. ACCEPTANCE CRITERIA

The implementation is considered successful when:

### Visual

-   The first screen does not look like a generic dashboard.
-   Process nodes are immediately recognizable.
-   The semaphore looks like a gate.
-   Mutex looks like a lock.
-   Shared memory feels like a central resource core.
-   The entire screen communicates system flow.
-   Black/white dominates the visual identity.
-   Signal colors are used sparingly.

### Functional

-   Processes actually move through states.
-   Semaphore capacity is real.
-   Waiting occurs when semaphore capacity is full.
-   Mutex ownership is exclusive.
-   Waiting processes are displayed.
-   Critical section ownership is visible.
-   Shared memory changes according to actual operations.
-   Events reflect real simulation actions.
-   Race Lab can demonstrate synchronized vs unsynchronized behavior.

### Academic

The interface should make it possible for a presenter to explain:

``` text
Process
Semaphore
Counting Semaphore
Binary Semaphore
Mutex
Critical Section
Shared Memory
Race Condition
Synchronization
IPC
```

without relying entirely on slides.

------------------------------------------------------------------------

# 59. PRESENTATION STORY

Recommended presentation sequence:

## Step 1 --- Introduce the problem

``` text
MULTI-PROCESS RESOURCE CONTROL
```

Explain that multiple processes compete for shared resources.

## Step 2 --- Show the Process Field

``` text
○ P4210
○ P4211
○ P4212
○ P4213
```

Explain that each node is a process.

## Step 3 --- Trigger the Semaphore

``` text
SEM_GATE
03 / 03
```

Fill all permits.

Show the next process waiting.

## Step 4 --- Trigger Mutex

``` text
SEM_MUTEX
LOCKED
OWNER: P4212
```

Show another process waiting.

## Step 5 --- Enter Critical Section

Show P4212 entering the critical section.

## Step 6 --- Modify Shared Memory

Show the shared value changing.

## Step 7 --- Release

Show:

``` text
MUTEX_RELEASE
SEM_RELEASE
```

and the waiting process moving forward.

## Step 8 --- Race Lab

Turn synchronization off.

Create a race condition.

Show:

``` text
EXPECTED ≠ ACTUAL
```

This is the final "wow" moment.

------------------------------------------------------------------------

# 60. FINAL DESIGN STATEMENT

**SYNCGATE --- PROCESS THEATER**

> A cinematic real-time visualization of processes competing for shared
> resources.

The interface should feel less like:

``` text
SYSTEM ADMIN DASHBOARD
```

and more like:

``` text
A CONTROL ROOM FOR OPERATING SYSTEM SYNCHRONIZATION
```

The most important design rule is:

> **Do not visualize statistics about the system. Visualize the system
> itself.**

Processes must move.

Resources must become occupied.

Semaphores must fill.

Locks must close.

Critical sections must activate.

Shared memory must change.

Race conditions must become visible.

The UI should not merely tell the audience that synchronization exists.

**The UI should make synchronization observable.**
