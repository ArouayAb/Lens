import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import { afterEach, beforeEach, describe, it } from "node:test";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { InMemoryTransport } from "@modelcontextprotocol/sdk/inMemory.js";
import { ToolListChangedNotificationSchema } from "@modelcontextprotocol/sdk/types.js";
import { ZoomMcpServer } from "../../src/mcp/Server.ts";
import { toolNameOf } from "../../src/mcp/Tools.ts";
import { Session } from "../../src/session/Session.ts";
import { FakeEngine } from "../support/FakeEngine.ts";

const program = new URL("../support/fake-program.ts", import.meta.url).pathname;

interface Text { type: "text"; text: string }
interface Picture { type: "image"; data: string; mimeType: string }
type Content = (Text | Picture)[];
const textOf = (result: unknown): string => (((result as { content: Content }).content).find((part) => part.type === "text") as Text).text;

describe("the MCP server", () => {
  let engine: FakeEngine;
  let zoom: ZoomMcpServer;
  let client: Client;
  let toolListChanges = 0;

  beforeEach(async () => {
    engine = await FakeEngine.start();
    zoom = new ZoomMcpServer();
    client = new Client({ name: "test", version: "1" });
    const [clientSide, serverSide] = InMemoryTransport.createLinkedPair();
    toolListChanges = 0;
    client.setNotificationHandler(ToolListChangedNotificationSchema, () => void toolListChanges++);
    await Promise.all([zoom.server.connect(serverSide), client.connect(clientSide)]);
  });
  afterEach(async () => {
    await zoom.shutdown();
    await client.close();
    await engine.close();
  });

  const names = async (): Promise<string[]> => (await client.listTools()).tools.map((tool) => tool.name);
  const attach = () => client.callTool({ name: "zoom_attach", arguments: { socket: engine.socketPath } });

  it("tells the client how to use it when it connects, without naming a method of any engine", async () => {
    const text = client.getInstructions() ?? "";
    assert.match(text, /zoom_launch/);
    assert.match(text, /zoom_attach/);
    assert.match(text, /observer/);
    assert.match(text, /clock/);
    assert.match(text, /held at its first frame/);
    assert.match(text, /zoom:\/\/events/);
    assert.equal(/\b(session|capture|world|trace)\.[A-Za-z]|session_(step|state)/.test(text), false, "the instructions name an engine method");
  });

  it("offers only the tools that open the conversation until an engine is attached", async () => {
    assert.deepEqual((await names()).sort(), ["zoom_attach", "zoom_call", "zoom_close", "zoom_launch", "zoom_status"]);
    assert.deepEqual(JSON.parse(textOf(await client.callTool({ name: "zoom_status", arguments: {} }))), { attached: false });
    assert.deepEqual((await client.listResources()).resources, []);
  });

  it("makes a tool for every method the engine describes, from what it says and nothing else, and tells the client the list changed", async () => {
    await attach();
    await new Promise((resolve) => setTimeout(resolve, 20));
    assert.ok(toolListChanges >= 1);
    const session = await Session.attach(engine.socketPath, "observer"); // the same description, read separately
    const tools = new Map((await client.listTools()).tools.map((tool) => [tool.name, tool]));
    for (const method of session.catalog.methods.values()) {
      const tool = tools.get(toolNameOf(method.name));
      assert.ok(tool, `a tool for ${method.name}`);
      assert.match(tool.description ?? "", new RegExp(method.summary.replace(/[.*+?^${}()|[\]\\]/g, "\\$&")));
      assert.deepEqual(tool.inputSchema, method.params, `the schema of ${method.name} is the engine's`);
      assert.equal(tool.annotations?.readOnlyHint, method.role === "observer");
      if (method.errors.length > 0) assert.match(tool.description ?? "", new RegExp(method.errors[0]!));
    }
    assert.equal(tools.size, 5 + session.catalog.methods.size); // the five that open the conversation, and one for each method
    await session.close();
  });

  it("calls a method through its tool and gives its result as text", async () => {
    await attach();
    const result = await client.callTool({ name: "test_echo", arguments: { text: "hi" } });
    assert.notEqual(result.isError, true);
    assert.deepEqual(JSON.parse(textOf(result)), { echo: { text: "hi" } });
    assert.deepEqual(JSON.parse(textOf(await client.callTool({ name: "zoom_call", arguments: { method: "test.echo", params: { n: 1 } } }))), { echo: { n: 1 } });
  });

  it("gives an engine's refusal as an error result the model can read, with its advice and data", async () => {
    await attach();
    const result = await client.callTool({ name: "test_fail", arguments: {} });
    assert.equal(result.isError, true);
    const error = (JSON.parse(textOf(result)) as { error: { name: string; message: string; data: unknown } }).error;
    assert.equal(error.name, "bad_entity");
    assert.match(error.message, /pick one from the list/);
    assert.deepEqual(error.data, { entity: 9 });
  });

  it("says to attach first when no engine is attached", async () => {
    const result = await client.callTool({ name: "zoom_call", arguments: { method: "test.echo" } });
    assert.equal(result.isError, true);
    assert.match(textOf(result), /zoom_launch|zoom_attach/);
    const unknown = await client.callTool({ name: "test_echo", arguments: {} }); // a tool that only exists once an engine is attached
    assert.equal(unknown.isError, true);
    assert.match(textOf(unknown), /no engine is attached/);
  });

  it("shows a picture as an image and describes other data without pasting it", async () => {
    await attach();
    const result = await client.callTool({ name: "test_picture", arguments: {} });
    const content = (result as { content: Content }).content;
    const picture = content.find((part) => part.type === "image") as Picture;
    assert.equal(picture.mimeType, "image/png");
    assert.equal(Buffer.from(picture.data, "base64").subarray(1, 4).toString(), "PNG");
    assert.ok(content.some((part) => part.type === "text" && /application\/octet-stream, 3 bytes/.test(part.text)));
  });

  it("reports the progress of a long call as MCP progress notifications", async () => {
    await attach();
    const seen: { progress: number; total?: number | undefined }[] = [];
    await client.callTool({ name: "test_step", arguments: { frames: 8 } }, undefined, { onprogress: (progress) => void seen.push(progress) });
    assert.ok(seen.length >= 1);
    assert.ok(seen.every((p) => p.total === 8));
    assert.deepEqual(seen.map((p) => p.progress), [...seen.map((p) => p.progress)].sort((a, b) => a - b));
  });

  it("asks the engine to cancel when the client cancels the call", async () => {
    await attach();
    const controller = new AbortController();
    const call = client.callTool({ name: "test_hang", arguments: {} }, undefined, { signal: controller.signal });
    setTimeout(() => controller.abort(), 40);
    await assert.rejects(call);
    for (let wait = 0; wait < 50 && !engine.received.some((m) => m.method === "cancel"); wait++) await new Promise((resolve) => setTimeout(resolve, 10));
    assert.ok(engine.received.some((m) => m.method === "cancel"));
  });

  it("keeps the engine's events as a resource that is read with a cursor", async () => {
    await attach();
    assert.deepEqual((await client.listResources()).resources.map((r) => r.uri), ["zoom://events"]);
    await client.callTool({ name: "test_step", arguments: { frames: 8 } });
    const first = JSON.parse(((await client.readResource({ uri: "zoom://events" })).contents[0] as { text: string }).text) as { events: { kind: string }[]; next: number; attached: boolean };
    assert.equal(first.attached, true);
    assert.ok(first.events.length >= 1);
    assert.equal(first.events[0]!.kind, "progress");
    const again = JSON.parse(((await client.readResource({ uri: `zoom://events?since=${first.next}` })).contents[0] as { text: string }).text) as { events: unknown[]; next: number };
    assert.equal(again.events.length, 0);
    assert.equal(again.next, first.next);
    assert.ok((await client.listResourceTemplates()).resourceTemplates.some((t) => t.uriTemplate.startsWith("zoom://events")));
  });

  it("closes the session: the tools of the methods go away and the engine is left running", async () => {
    await attach();
    assert.ok((await names()).includes("test_echo"));
    await client.callTool({ name: "zoom_close", arguments: {} });
    assert.equal((await names()).includes("test_echo"), false);
    assert.ok(fs.existsSync(engine.socketPath)); // an attached program is not ours to end
  });

  it("forgets the tools when the engine goes away", async () => {
    await attach();
    const before = toolListChanges;
    engine.dropClients();
    for (let wait = 0; wait < 50 && toolListChanges === before; wait++) await new Promise((resolve) => setTimeout(resolve, 10));
    assert.ok(toolListChanges > before);
    assert.equal((await names()).includes("test_echo"), false);
    assert.equal(JSON.parse(textOf(await client.callTool({ name: "zoom_status", arguments: {} }))).attached, false);
  });

  it("launches a program, attaches, and ends the program when the session is closed", async () => {
    const result = await client.callTool({ name: "zoom_launch", arguments: { command: process.execPath, args: [program, "--mine"] } });
    assert.notEqual(result.isError, true);
    const status = JSON.parse(textOf(result)) as { attached: boolean; ownsProgram: boolean; socket: string };
    assert.equal(status.attached, true);
    assert.equal(status.ownsProgram, true);
    assert.ok(status.socket.startsWith("/tmp/zoom-"));
    assert.ok((await names()).includes("test_echo"));
    await client.callTool({ name: "zoom_close", arguments: {} });
    assert.equal(fs.existsSync(status.socket), false);
  });

  it("says why a program could not be launched, as an error result", async () => {
    const result = await client.callTool({ name: "zoom_launch", arguments: { command: process.execPath, args: [program, "--crash"] } });
    assert.equal(result.isError, true);
    assert.match(textOf(result), /cannot_launch/);
    assert.match(textOf(result), /asked to crash/);
  });
});

describe("what the client's own source knows", () => {
  it("names no method of any engine: the tools are made of what the engine says", () => {
    const root = new URL("../../src", import.meta.url).pathname;
    const files: string[] = [];
    const walk = (dir: string): void => {
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) walk(full);
        else if (full.endsWith(".ts")) files.push(full);
      }
    };
    walk(root);
    assert.ok(files.length >= 8);
    for (const file of files) {
      const text = fs.readFileSync(file, "utf8");
      const found = text.match(/["'`](session|capture|measure|world|trace|plan|ext|camera|scene|asset|entity)\.[A-Za-z]/);
      assert.equal(found, null, `${path.relative(root, file)} names an engine method: ${found?.[0]}`);
    }
  });
});
