import type { EngineEvent } from "../protocol/Connection.ts";

// The engine's events, kept in a ring with a cursor: a reader says where it was and gets what came after, so nothing is read twice and nothing is missed unless the ring overflowed.
export class EventLog {
  private readonly events: { cursor: number; event: EngineEvent }[] = [];
  private nextCursor = 1;
  private readonly capacity: number;

  constructor(capacity = 1000) {
    this.capacity = capacity;
  }

  add(event: EngineEvent): void {
    this.events.push({ cursor: this.nextCursor++, event });
    if (this.events.length > this.capacity) this.events.shift();
  }

  // The events after `since` (0 for all that are kept), and the cursor to give next time. `lost` is true when the ring overwrote events the reader had not seen.
  since(since = 0, limit = 200): { events: EngineEvent[]; next: number; lost: boolean } {
    const first = this.events[0]?.cursor ?? this.nextCursor;
    const lost = since + 1 < first && since > 0;
    const picked = this.events.filter((entry) => entry.cursor > since).slice(0, limit);
    const next = picked.length > 0 ? picked[picked.length - 1]!.cursor : Math.max(since, this.nextCursor - 1);
    return { events: picked.map((entry) => entry.event), next, lost };
  }
}
