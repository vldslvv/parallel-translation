# Computational Graph Execution Design

## Status

This is a proposal for replacing the orchestration in `src/app.cpp`. The first
design step is to define what happens when a caller requests one output. The
concurrency and runtime sections describe how that model could scale later.
The initial scope is one document per run, with incremental reads, bounded
work in flight and ordered writes to one or more destinations.

## Vertex contracts

Only text travels along data edges. The graph has three kinds of vertex.

| Vertex | Signature | State across requests |
| --- | --- | --- |
| Input | `path -> str` or `() -> str` | Owns the source, its position and EOF status. |
| Intermediate | `str -> str` | Normally stateless. Each call transforms one chunk. |
| Output | `str -> bool` | Owns destination state and a cursor for the next tick. Returns `true` on success and `false` on failure. |

These signatures describe successful data flow. EOF and errors travel through
the executor separately. An empty string is a valid chunk. An output's boolean
acknowledges the write and cannot serve as a text dependency.

## Requesting an output

Each output starts with its own cursor at tick 0. Pulling an output asks for
the next chunk **for that output**. The executor computes each dependency at
most once per tick, even when outputs pull at different times.

```text
                          +--> translate ------> output A
input --> normalize ------+
                          +--> add macrons ----> output B
```

| Request | Tick delivered | Work performed | Next A | Next B |
| --- | --- | --- | --- | --- |
| `request(A)` | 0 | Read, normalize, translate, write A | 1 | 0 |
| `request(A)` | 1 | Read, normalize, translate, write A | 2 | 0 |
| `request(B)` | 0 | Reuse normalized text, add macrons, write B | 2 | 1 |
| `request(B)` | 1 | Reuse normalized text, add macrons, write B | 2 | 2 |

Each request returns success, EOF or failure. Building the graph reads no
text. To process a whole document, the caller can pull A to EOF before
starting B, alternate pulls, or request both together. A grouped request
advances each selected output from its own cursor.

### Executing a request

Once the graph is defined, the builder sorts it topologically and stores a
filtered execution order for each output. For the graph above, the orders are

```text
A: input → normalize → translate   → output A
B: input → normalize → add macrons → output B
```

1. Read the output's cursor to determine the requested tick.
2. Iterate through its precomputed order. For each dependency, reuse the
   cached text for `(vertex, tick)` if present.
3. On a cache miss, evaluate the vertex and store its result. An input
   reads a new chunk only for a previously unissued tick.
4. Call the output with its text. Advance its cursor only on success.
5. Release a cached value once every output downstream of that vertex has
   advanced past its tick. Release all remaining values when the run ends.

In the example, A can finish the entire document while B is idle. The
executor retains the input and normalized chunks for B. It can discard each translation
as soon as A accepts it. There is no limit on the distance between cursors,
so retained text can grow with the document size.

## Tick identity

The executor assigns one tick ID per emitted chunk. IDs start at zero and
are contiguous within a document. EOF and read errors consume no ID.
The executor keeps the ID alongside the text and passes only the text into
each vertex.

```cpp
using TickSequence = std::uint64_t;

struct Tick {
    TickSequence sequence;
    std::string text;
};
```

A future multi-document executor could track the document alongside the sequence.

```cpp
struct TickId {
    DocumentId document;
    TickSequence sequence;
};
```

All one-to-one transformations preserve the tick ID. Fan-out distributes the same
ID to every branch. A join combines only inputs carrying the same ID.

## Vertex responsibilities

### Input

A file input binds its path when the document opens. Each call with that path
resumes the same stream. A pathless source can generate text on demand using
its own state. A new document starts with fresh input state.

The existing `txt_reader` and `pdf_reader` functions return generators. A file
input can retain the generator and its iterator, starting iteration on the first
request and advancing only when a new tick is needed. The path must stay alive for
the generator's lifetime. Recreating the generator per request would restart the
document. After EOF, further requests return EOF without advancing the iterator.

### Intermediate

```cpp
using TextTransform = std::function<std::string(std::string_view)>;
```

An intermediate has exactly one text producer and returns one string. It never
receives a tick ID, a collection of branch values, a path, or a writer. Its
result should be independent of previous requests. Internal optimizations such
as a cache must preserve that behavior and be safe under the chosen concurrency
limit.

### Fan-out

The executor can give several consumers a view of the same immutable string.
It owns the string until the last consumer for that tick finishes. Fan-out needs
no intermediate vertex returning a collection.

### Output

```cpp
using TextOutput = std::function<bool(std::string_view)>;
```

The output retains its open file, PDF page and cursor, or other destination
state between calls. The executor handles ordering before calling the output.
Opening, finishing and aborting the destination are lifecycle operations outside
the per-chunk signature. A writer that buffers text beyond a call must own a
copy. Finalization can still fail after successful per-chunk writes.

### Where the original and translation meet

The application translates the raw input and independently postprocesses the
original. The existing `FormattedWriter` takes both strings so that PDF and TXT
can format them differently. A two-argument join would violate the intermediate
contract.

One proposal is to let the executor match both branch results by tick and
deliver them to two unary output callbacks on the same writer. The first
stores the original and the second calls `FormattedWriter` with the stored
original and the translation. The executor would schedule these callbacks as
a unit in that order, with no intervening tick. It would acknowledge the pair
only after the formatted write succeeds. This keeps the pair inside the writer
and avoids encoding two strings into one with a delimiter.

The choice of how to expose a paired writer to callers remains open.

## Concurrent execution

Start with one request at a time. Later, the executor can limit the number
of active computations while allowing outputs to advance independently.
Completed values waiting in the cache occupy no execution slots.

If two pulls need the same vertex and tick concurrently, the executor
shares the in-progress computation. It serializes reads from each input
and writes to each destination. Independent transformations can run in
parallel.

## Writer ordering

The executor must deliver each writer's requested ticks in document order.
A simple option is to queue the results of concurrent work in request order
and commit from the front. Alternatively, a sequencer can buffer completed
results by tick ID. In this example the writer receives every tick.

```text
receive tick 1  -> buffer 1
receive tick 3  -> buffer 1, 3
receive tick 0  -> write 0, 1; buffer 3
receive tick 2  -> write 2, 3
```

Each writer commits contiguous ticks starting at zero. If several pulls for
one writer overlap, the executor reserves distinct ticks and advances the
writer's cursor only as each write succeeds in order.

### EOF and finalization

When the reader reaches EOF, the executor records the total number of ticks.
An output with a cursor below that total can still pull its remaining ticks
from cached dependencies. Each writer finishes once it has committed all
its ticks. Further pulls on that output return EOF without invoking it again.

## Failure handling

A read error, a failed transformation, a failed pairing, a `false` result
from an output, or a failure during finalization fails the document run.
There is no filtering in the initial model. Every intermediate produces one
string on success, including when that string is empty.

1. Stop reading new chunks.
2. Cancel or drain outstanding work.
3. Abort the active writers and discard pending results.
4. Return a structured error identifying the failing vertex and tick if known.

Writers should preferably target temporary files and commit/rename them only after
the graph and all writers finish successfully. This avoids presenting a partial
document as a successful output.

## Graph construction and validation

The first version should build a static, typed graph in C++. Runtime configuration
may select implementations and concurrency values without allowing arbitrary graph
definitions yet.

The graph builder checks the following conditions.

- The graph is acyclic. Run Kahn's topological sort once during construction.
  If it emits fewer nodes than the graph contains, reject the graph as cyclic.
- Inputs have no text dependencies.
- Each intermediate and output has exactly one text producer.
- Only inputs and intermediates can produce text. Outputs are terminal.
- Any paired writer has both required branches from the same document.
- Concurrency limits are valid.

For each output, the builder marks its transitive dependencies and filters
the global order to those vertices followed by the output itself. It also
records which outputs depend on each vertex so the executor can release
cached values as their cursors advance.

All requests reuse these orders. If the graph later supports adding or
removing vertices or edges, rerun Kahn's algorithm and rebuild the derived
orders and dependency sets after each topology change. Advancing a cursor
or caching a value leaves the topology unchanged.

The two callbacks below belong to one destination.

```text
reader
  +----> original postprocessing ----> store original  ┐
  +----> translation ----------------> write pair      ┘ same writer, same tick
```

A PDF writer and a text writer could each have their own pair of callbacks
and share both transformations.

## Runtime choice

The domain graph API should not expose a particular scheduling library.

For a single lockstep tick at a time, a custom topological executor is small. Once
multiple ticks execute concurrently, the runtime must handle ready-node scheduling,
per-node concurrency, keyed joins, bounded admission, ordering, cancellation, and
completion. That implementation is no longer trivial.

One runtime option is oneTBB Flow Graph. Its components map to these tasks.

- `input_node` for the reader source
- `function_node` for text transformations and writer calls
- multiple outgoing edges or `broadcast_node` for fan-out
- key-matching `join_node` for per-tick joins and sink acknowledgements
- `sequencer_node` before each ordered writer
- `limiter_node` for the in-flight window

The executor should keep scheduling and tick matching behind the three
vertex contracts. A custom runtime remains possible if the final topology and
execution requirements prove sufficiently small.

## Suggested implementation sequence

1. Define the three vertex contracts and the request result.
2. Validate a static graph and implement one request for a single output.
3. Test repeated requests using a stateful input and output, then add shared
   dependencies and multiple outputs.
4. Agree on how a writer receives an original and translation together.
5. Adapt the existing readers, translators and writers in `src/app.cpp`.
6. Add ordered concurrent execution, bounded admission and failure cleanup.
7. Evaluate the custom executor against oneTBB before expanding it further.

## Tests required

- Constructing the graph does not read from the input or invoke outputs.
- The graph is sorted once. Repeated pulls reuse each output's execution order.
- Requesting A leaves unrelated inputs, transformations and B untouched.
- Repeated requests resume the same file and append to the same destination.
- A pathless generator advances once per new tick.
- Pulling A twice and then B twice reads two chunks and normalizes each once.
- Concurrent pulls for the same shared value execute its producer once.
- Cached text is released after the last dependent output consumes its tick.
- Empty text reaches the output. EOF never invokes an output or restarts the input.
- A `false` result from an output is reported as failure, distinct from EOF.
- Cycles, missing producers and attempts to consume a boolean as text are rejected.
- Tick IDs start at zero and are contiguous for each document.
- Transformations and fan-out preserve tick IDs.
- Joins never combine values from different ticks.
- Out-of-order completion is written in the original order.
- Each output commits its ticks exactly once, without gaps.
- B can start after A reaches EOF and still receive every chunk in order.
- An idle B never prevents A from advancing beyond the active computation limit.
- Multiple writers all receive every routed tick.
- A writer is finalized only after all ticks have been committed.
- Reader, transformation, join, and writer failures cancel the run and abort outputs.

## Open decisions

- How to request a paired writer while keeping each callback unary.
- Whether the first concurrent runtime will be custom or based on oneTBB.
- Whether any writer may be optional/best-effort instead of participating in global
  completion.
- Whether formatting remains inside writers or expensive formatting becomes a
  separate parallel render node.
- The exact structured error and cancellation types.
- Whether pause/resume requires durable tick checkpoints or only in-process control.
