import assert from "node:assert/strict";
import { describe, it } from "node:test";
import { toolFor } from "../../src/mcp/Tools.ts";
import type { MethodDescription } from "../../src/session/Catalog.ts";
import { disagreements } from "../support/conformance.ts";

const step: MethodDescription = {
  name: "session.step",
  since: "1.0",
  summary: "Runs frames.",
  role: "controller",
  params: { type: "object", required: ["frames"], properties: { frames: { type: "integer", minimum: 1 } } },
  result: { type: "object" },
  errors: ["bad_params"],
  examples: [],
};
const state: MethodDescription = { ...step, name: "session.state", role: "observer", params: { type: "object", properties: {} } };

describe("the conformance check of the adapter", () => {
  it("finds nothing when the tools are made from what the engine describes, whatever the order of the keys", () => {
    const tools = [step, state].map(toolFor);
    assert.deepEqual(disagreements(tools, [step, state]), []);
    const reordered = { ...tools[0]!, inputSchema: { properties: { frames: { minimum: 1, type: "integer" } }, required: ["frames"], type: "object" } };
    assert.deepEqual(disagreements([reordered, tools[1]!], [step, state]), []);
  });

  it("fails when a tool has another schema than describe, another role, or is missing", () => {
    const [stepTool, stateTool] = [step, state].map(toolFor) as [ReturnType<typeof toolFor>, ReturnType<typeof toolFor>];
    assert.deepEqual(disagreements([{ ...stepTool, inputSchema: { type: "object" } }, stateTool], [step, state]), ["session.step: another schema"]);
    assert.deepEqual(disagreements([{ ...stepTool, annotations: { readOnlyHint: true } }, stateTool], [step, state]), ["session.step: another role"]);
    assert.deepEqual(disagreements([stepTool], [step, state]), ["session.state: no tool"]);
  });
});
