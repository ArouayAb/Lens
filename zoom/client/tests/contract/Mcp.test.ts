import assert from "node:assert/strict";
import fs from "node:fs";
import { describe, it } from "node:test";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { Session } from "../../src/session/Session.ts";
import { disagreements } from "../support/conformance.ts";

// The whole path a model uses: the MCP server as its own process on standard input and output, launching a real engine, stepping it and reading it back. Skipped without LENS_HELLO_EXE.
const hello = process.env["LENS_HELLO_EXE"];
const main = new URL("../../src/mcp/main.ts", import.meta.url).pathname;
const options = { skip: hello ? false : "set LENS_HELLO_EXE to the path of lens_hello to run the contract tests" };

const textOf = (result: unknown): string => ((result as { content: { type: string; text: string }[] }).content.find((part) => part.type === "text")!).text;

describe("the MCP server as a process, with a real engine", options, () => {
  it("launches the engine, steps it and reads its state in a few tool calls, with no files", async () => {
    const transport = new StdioClientTransport({ command: process.execPath, args: [main], stderr: "pipe" });
    const client = new Client({ name: "test", version: "1" });
    await client.connect(transport);
    try {
      const before = (await client.listTools()).tools.map((tool) => tool.name);
      assert.equal(before.includes("session_step"), false); // no engine yet

      const launched = JSON.parse(textOf(await client.callTool({ name: "zoom_launch", arguments: { command: hello!, args: ["--headless", "--backend", "null"] } }))) as { attached: boolean; engine: { backend: string } };
      assert.equal(launched.attached, true);
      assert.equal(launched.engine.backend, "null");

      const tools = (await client.listTools()).tools;
      const step = tools.find((tool) => tool.name === "session_step");
      assert.ok(step, "the tool of the engine's step method appeared");
      assert.deepEqual((step.inputSchema as { required: string[] }).required, ["frames"]);

      const progress: number[] = [];
      const stepped = JSON.parse(textOf(await client.callTool({ name: "session_step", arguments: { frames: 90 } }, undefined, { onprogress: (p) => void progress.push(p.progress) }))) as { frame: string };
      assert.equal(stepped.frame, "90");
      // Progress is best effort on the MCP side: the SDK's client drops a notification that arrives in the same read as the result, which a quick engine makes happen. What the engine said is all in the events.
      assert.ok(progress.length >= 1 && progress[0] === 30, `progress seen: ${progress}`);
      const events = JSON.parse(((await client.readResource({ uri: "zoom://events" })).contents[0] as { text: string }).text) as { events: { kind: string; framesDone: number }[] };
      assert.deepEqual(events.events.filter((event) => event.kind === "progress").map((event) => event.framesDone), [30, 60]);

      const state = JSON.parse(textOf(await client.callTool({ name: "session_state", arguments: {} }))) as { state: string; frame: string };
      assert.deepEqual([state.state, state.frame], ["paused", "90"]);

      const refused = await client.callTool({ name: "session_step", arguments: { frames: 0 } });
      assert.equal(refused.isError, true);
      assert.match(textOf(refused), /params\.frames/);

      await client.callTool({ name: "zoom_close", arguments: {} });
      assert.equal((await client.listTools()).tools.some((tool) => tool.name === "session_step"), false);
    } finally {
      await client.close();
    }
  });

  it("makes one tool for each method the engine describes, with the engine's own schema: the adapter and describe cannot disagree", async () => {
    const transport = new StdioClientTransport({ command: process.execPath, args: [main], stderr: "pipe" });
    const client = new Client({ name: "test", version: "1" });
    await client.connect(transport);
    try {
      await client.callTool({ name: "zoom_launch", arguments: { command: hello!, args: ["--headless", "--backend", "null"] } });
      const status = JSON.parse(textOf(await client.callTool({ name: "zoom_status", arguments: {} }))) as { socket: string };
      const observer = await Session.attach(status.socket, "observer"); // what the engine describes, read by a second client
      const tools = (await client.listTools()).tools;
      const methods = [...observer.catalog.methods.values()];
      assert.ok(methods.length >= 10, `compared only ${methods.length} methods`);
      assert.deepEqual(disagreements(tools, methods), []);
      await observer.close();
      await client.callTool({ name: "zoom_close", arguments: {} });
    } finally {
      await client.close();
    }
  });

  it("ends the program it launched when the client goes away without closing the session", async () => {
    const transport = new StdioClientTransport({ command: process.execPath, args: [main], stderr: "pipe" });
    const client = new Client({ name: "test", version: "1" });
    await client.connect(transport);
    const status = JSON.parse(textOf(await client.callTool({ name: "zoom_launch", arguments: { command: hello!, args: ["--headless", "--backend", "null"] } }))) as { socket: string };
    assert.ok(fs.existsSync(status.socket));
    await client.close(); // no zoom_close: the MCP server's input ends
    for (let wait = 0; wait < 100 && fs.existsSync(status.socket); wait++) await new Promise((resolve) => setTimeout(resolve, 50));
    assert.equal(fs.existsSync(status.socket), false);
  });
});
