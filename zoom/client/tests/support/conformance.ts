import type { MethodDescription } from "../../src/session/Catalog.ts";
import { toolNameOf } from "../../src/mcp/Tools.ts";

interface ListedTool {
  name: string;
  inputSchema: unknown;
  annotations?: { readOnlyHint?: boolean };
}

// The methods whose tool is not what the engine describes: no tool for the method, another schema than the engine's, or a tool that says it only reads when the method changes the engine (or the other way). The methods of the connection itself
// (hello, describe, cancel) have no tool. An empty list means the adapter and `describe` agree.
export function disagreements(tools: ListedTool[], methods: MethodDescription[]): string[] {
  const byName = new Map(tools.map((tool) => [tool.name, tool]));
  const found: string[] = [];
  for (const method of methods) {
    const tool = byName.get(toolNameOf(method.name));
    if (!tool) {
      found.push(`${method.name}: no tool`);
      continue;
    }
    if (canonical(tool.inputSchema) !== canonical(method.params)) found.push(`${method.name}: another schema`);
    if ((tool.annotations?.readOnlyHint === true) !== (method.role === "observer")) found.push(`${method.name}: another role`);
  }
  return found;
}

// The same text for the same value whatever the order of the keys.
function canonical(value: unknown): string {
  if (Array.isArray(value)) return `[${value.map(canonical).join(",")}]`;
  if (value && typeof value === "object") return `{${Object.keys(value).sort().map((key) => `${JSON.stringify(key)}:${canonical((value as Record<string, unknown>)[key])}`).join(",")}}`;
  return JSON.stringify(value);
}
