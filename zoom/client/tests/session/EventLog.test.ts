import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { EventLog } from "../../src/session/EventLog.ts";

const event = (n: number) => ({ seq: String(n), kind: "k", n });

describe("EventLog", () => {
  it("gives what came after a cursor, and the cursor to give next time", () => {
    const log = new EventLog();
    for (let n = 1; n <= 5; n++) log.add(event(n));
    const first = log.since(0);
    assert.equal(first.events.length, 5);
    assert.equal(first.next, 5);
    log.add(event(6));
    log.add(event(7));
    const second = log.since(first.next);
    assert.deepEqual(second.events.map((e) => e["n"]), [6, 7]);
    assert.equal(second.next, 7);
    assert.equal(log.since(second.next).events.length, 0);
    assert.equal(log.since(second.next).next, 7); // nothing new: the same cursor
  });

  it("keeps only its capacity, and says when a reader missed events", () => {
    const log = new EventLog(3);
    for (let n = 1; n <= 10; n++) log.add(event(n));
    const all = log.since(0);
    assert.deepEqual(all.events.map((e) => e["n"]), [8, 9, 10]);
    assert.equal(log.since(2).lost, true); // events 3 to 7 are gone
    assert.equal(log.since(7).lost, false);
  });

  it("limits what one read returns", () => {
    const log = new EventLog();
    for (let n = 1; n <= 10; n++) log.add(event(n));
    const page = log.since(0, 4);
    assert.equal(page.events.length, 4);
    assert.equal(page.next, 4);
    assert.equal(log.since(page.next, 4).events[0]!["n"], 5);
  });

  it("is empty at the start, and the cursor starts at 0", () => {
    assert.deepEqual(new EventLog().since(0), { events: [], next: 0, lost: false });
  });
});
