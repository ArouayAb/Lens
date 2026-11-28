import assert from "node:assert/strict";
import net from "node:net";
import { afterEach, beforeEach, describe, it } from "node:test";
import { Connection } from "../../src/protocol/Connection.ts";
import { ZoomError } from "../../src/protocol/Errors.ts";
import { FakeEngine } from "../support/FakeEngine.ts";

describe("Connection", () => {
  let engine: FakeEngine;
  let connection: Connection;
  beforeEach(async () => {
    engine = await FakeEngine.start();
    connection = await Connection.connect(engine.socketPath);
  });
  afterEach(async () => {
    connection.close();
    await engine.close();
  });

  it("sends a request and gives back its result", async () => {
    const reply = await connection.request("test.echo", { text: "hi" });
    assert.deepEqual(reply.result, { echo: { text: "hi" } });
    assert.deepEqual(reply.blobs, []);
  });

  it("answers several requests at once, each to its own caller", async () => {
    const [a, b, c] = await Promise.all([connection.request("test.echo", { n: 1 }), connection.request("test.echo", { n: 2 }), connection.request("test.echo", { n: 3 })]);
    assert.deepEqual([a.result, b.result, c.result], [{ echo: { n: 1 } }, { echo: { n: 2 } }, { echo: { n: 3 } }]);
  });

  it("turns an error response into a ZoomError with the code, the name, the advice and the data", async () => {
    await assert.rejects(connection.request("test.fail"), (error: unknown) => {
      assert.ok(error instanceof ZoomError);
      assert.equal(error.code, 1004);
      assert.equal(error.zoomName, "bad_entity");
      assert.match(error.message, /pick one from the list/);
      assert.deepEqual(error.data, { entity: 9 });
      return true;
    });
  });

  it("returns the blobs of a response beside its result", async () => {
    const reply = await connection.request("test.picture");
    assert.equal(reply.blobs.length, 2);
    assert.equal(reply.blobs[0]!.mime, "image/png");
    assert.equal(Buffer.from(reply.blobs[0]!.data, "base64").subarray(1, 4).toString(), "PNG");
  });

  it("emits the engine's events, in order, while a request is running", async () => {
    const events: { kind: string; seq: string; framesDone?: number }[] = [];
    connection.on("event", (event) => events.push(event));
    const reply = await connection.request("test.step", { frames: 8 });
    assert.equal(reply.result["frame"], "8");
    assert.ok(events.length >= 1);
    assert.ok(events.every((event) => event.kind === "progress" && /^[0-9]+$/.test(event.seq)));
    const done = events.map((event) => event.framesDone);
    assert.deepEqual(done, [...done].sort((x, y) => Number(x) - Number(y)));
  });

  it("asks the engine to cancel when the signal aborts, and gives the engine's own answer", async () => {
    const controller = new AbortController();
    const pending = connection.request("test.hang", {}, { signal: controller.signal });
    setTimeout(() => controller.abort(), 30);
    await assert.rejects(pending, (error: unknown) => error instanceof ZoomError && error.zoomName === "cancelled");
    assert.ok(engine.received.some((message) => message.method === "cancel"));
  });

  it("gives up after the timeout, saying so, without closing the connection", async () => {
    await assert.rejects(connection.request("test.hang", {}, { timeoutMs: 40 }), (error: unknown) => error instanceof ZoomError && error.zoomName === "timeout");
    assert.ok(connection.isOpen);
    assert.deepEqual((await connection.request("test.echo", { ok: true })).result, { echo: { ok: true } });
  });

  it("rejects what is waiting, and every later request, when the engine goes away", async () => {
    const closed = new Promise<void>((resolve) => connection.once("close", () => resolve()));
    const pending = connection.request("test.hang");
    engine.dropClients();
    await assert.rejects(pending, (error: unknown) => error instanceof ZoomError && error.zoomName === "disconnected");
    await closed;
    assert.equal(connection.isOpen, false);
    await assert.rejects(connection.request("test.echo"), (error: unknown) => error instanceof ZoomError && error.zoomName === "disconnected");
  });
});

describe("Connection with an engine that writes oddly", () => {
  it("puts back an answer that comes in pieces, ignores lines that are not messages, and reads two messages in one chunk", async () => {
    const dir = (await import("node:fs")).mkdtempSync("/tmp/zoomr-");
    const path = `${dir}/s`;
    const server = net.createServer((socket) => {
      socket.on("data", (chunk) => {
        const id = (JSON.parse(chunk.toString().trim()) as { id: number }).id;
        const answer = JSON.stringify({ jsonrpc: "2.0", id, result: { pieces: true } });
        socket.write("this is not json\n");
        socket.write(answer.slice(0, 10));
        setTimeout(() => socket.write(answer.slice(10) + "\n" + JSON.stringify({ jsonrpc: "2.0", method: "event", params: { kind: "late", seq: "1" } }) + "\n"), 20);
      });
    });
    await new Promise<void>((resolve) => server.listen(path, resolve));
    const connection = await Connection.connect(path);
    const events: unknown[] = [];
    connection.on("event", (event) => events.push(event));
    assert.deepEqual((await connection.request("x")).result, { pieces: true });
    await new Promise((resolve) => setTimeout(resolve, 20));
    assert.equal(events.length, 1);
    connection.close();
    server.close();
  });

  it("says what to do when there is no socket, or nobody listens on it", async () => {
    await assert.rejects(Connection.connect("/tmp/zoom-no-such-socket"), (error: unknown) => error instanceof ZoomError && error.zoomName === "not_connected" && /--inspect/.test(error.message));
    const fs = await import("node:fs");
    const dir = fs.mkdtempSync("/tmp/zoomr-");
    const leftover = net.createServer();
    await new Promise<void>((resolve) => leftover.listen(`${dir}/s`, resolve));
    leftover.close(); // the file may stay, with nobody behind it
    fs.writeFileSync(`${dir}/plain`, "not a socket");
    await assert.rejects(Connection.connect(`${dir}/plain`), (error: unknown) => error instanceof ZoomError && error.zoomName === "not_connected");
  });
});
