#!/usr/bin/env node
// Node unkernel helper used by scripts/setup.sh to extract Bionic libs and compile guest C shims.
import { createKernel, nodeFs, openDisk } from "unkernel/node";
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const __dirname = path.dirname(fileURLToPath(import.meta.url));
const ROOT = path.resolve(__dirname, "..");

const cmd = process.argv.slice(2).join(" ") || "uname -a";
const workDir = process.env.WORK_DIR || path.join(ROOT, "build/work");
const distroPath = process.env.DISTRO || path.join(ROOT, "build/alpine.erofs");
const kernelPath = process.env.KERNEL || path.join(ROOT, "node_modules/unkernel/dist/unkernel.wasm");
const sysImgPath = process.env.SYSIMG || "";
const sysImgOffset = Number(process.env.SYSIMG_OFFSET || 0);
const extraDiskPath = process.env.EXTRA_DISK || "";
const useNet = process.env.NET === "1";
const cpus = Number(process.env.CPUS || 1);
const memoryMiB = Number(process.env.MEM || 1024);
const timeoutMs = Number(process.env.TIMEOUT_MS || 180000);

fs.mkdirSync(workDir, { recursive: true });
const disks = [];
if (sysImgPath && fs.existsSync(sysImgPath)) {
  const base = await openDisk(sysImgPath, { readOnly: true });
  if (sysImgOffset > 0) {
    disks.push({
      size: base.size - sysImgOffset,
      flags: base.flags,
      read(off, views) { return base.read(off + sysImgOffset, views); },
      write() { throw new Error("read-only sliced disk"); },
      flush() { return base.flush(); },
      close() { return base.close(); },
    });
  } else {
    disks.push(base);
  }
}
if (extraDiskPath && fs.existsSync(extraDiskPath)) {
  disks.push(await openDisk(extraDiskPath, { readOnly: true }));
}

const t0 = performance.now();
const vm = await createKernel({
  kernel: kernelPath,
  distro: distroPath,
  memoryMiB,
  cpus,
  disks: disks.length ? disks : undefined,
  net: useNet ? { kind: "net", backend: { kind: "direct" }, hostLoopback: true } : undefined,
  mounts: {
    "/mnt/work": nodeFs(workDir),
    "/mnt/guest": nodeFs(path.join(ROOT, "guest")),
  },
  log: (m) => { if (process.env.VERBOSE === "1") console.error(m); },
});
const tBoot = performance.now() - t0;

try {
  const tExec0 = performance.now();
  const res = await vm.exec("/bin/sh", ["-c", cmd], {
    user: "root",
    signal: AbortSignal.timeout(timeoutMs),
  });
  const tExec = performance.now() - tExec0;
  if (res.stdout) process.stdout.write(res.stdout);
  if (res.stderr) process.stderr.write(res.stderr);
  console.error(`[run_guest] exit=${res.exitCode} boot=${tBoot.toFixed(1)}ms exec=${tExec.toFixed(1)}ms`);
  await vm.stop();
  process.exit(res.exitCode ?? 1);
} catch (err) {
  console.error("[run_guest] error:", err);
  await vm.stop().catch(() => {});
  process.exit(1);
}
