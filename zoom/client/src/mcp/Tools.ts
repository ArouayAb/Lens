import type { Reply } from "../protocol/Connection.ts";
import type { MethodDescription } from "../session/Catalog.ts";

// The names an MCP client may use for tools are letters, digits, underscores and dashes: a method named `a.b` becomes the tool `a_b`.
export function toolNameOf(method: string): string {
  return method.replaceAll(".", "_");
}

export interface ToolDefinition {
  name: string;
  description: string;
  inputSchema: Record<string, unknown>;
  annotations?: { readOnlyHint?: boolean; title?: string };
}

// A tool for each method the engine describes, made only from what it said: the summary, the role, the errors it may answer with, and its parameter schema as it is. Nothing here knows a method.
export function toolFor(method: MethodDescription): ToolDefinition {
  const needs = method.role === "controller" ? " Changes the state of the engine: needs the controller role." : " Only reads.";
  const errors = method.errors.length > 0 ? ` May refuse with: ${method.errors.join(", ")}.` : "";
  const note = method.deprecated ? " Deprecated." : "";
  return {
    name: toolNameOf(method.name),
    description: `${method.summary}${needs}${errors}${note} (engine method ${method.name})`,
    inputSchema: method.params,
    annotations: { readOnlyHint: method.role === "observer" },
  };
}

export interface Content {
  type: "text" | "image";
  text?: string;
  data?: string;
  mimeType?: string;
}

// What a tool call returns: the result as text, and each picture as an image the model can see. Data that is not a picture is described, not pasted (the command line saves it to a file).
export function contentOf(reply: Reply): Content[] {
  const content: Content[] = [{ type: "text", text: JSON.stringify(reply.result, null, 2) }];
  for (const blob of reply.blobs) {
    if (blob.mime.startsWith("image/")) content.push({ type: "image", data: blob.data, mimeType: blob.mime });
    else content.push({ type: "text", text: `(data ${blob.id}: ${blob.mime}, ${blob.size} bytes: not shown here)` });
  }
  return content;
}

// The progress a "progress" event of the engine tells, in the two numbers MCP wants: a field that ends in Done (or is called done) and one that ends in Total.
export function progressOf(params: Record<string, unknown>): { progress: number; total?: number } | undefined {
  let progress: number | undefined;
  let total: number | undefined;
  for (const [key, value] of Object.entries(params)) {
    if (typeof value !== "number") continue;
    if (/(^|[a-z])done$/i.test(key)) progress = value;
    else if (/(^|[a-z])total$/i.test(key)) total = value;
  }
  return progress === undefined ? undefined : { progress, ...(total === undefined ? {} : { total }) };
}
