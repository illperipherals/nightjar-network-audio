// SPDX-License-Identifier: Apache-2.0
// The trees that core.js works on: a folder that the browser may write to, and a folder that was only picked to read.

const hidden = (name) => name.startsWith("._") || name === ".DS_Store" || name.endsWith(".crswap");

function split(path) {
    const parts = path.split("/").filter(Boolean);
    if (!parts.length || parts.some((p) => p === "." || p === ".." || /[\\:\x00-\x1f]/.test(p))) throw new Error(`Bad path: ${path}`);
    return parts;
}

const ifThere = async (promise) => {
    try { return await promise; } catch (error) {
        if (error.name === "NotFoundError") return null;
        throw error;
    }
};

/** Chrome's and Edge's folder access. */
export function handleTree(root) {
    async function folder(parts, create = false) {
        let at = root;
        for (const part of parts) {
            at = create ? await at.getDirectoryHandle(part, { create }) : await ifThere(at.getDirectoryHandle(part));
            if (!at) return null;
        }
        return at;
    }
    async function walk(dir, prefix, found) {
        for await (const [name, handle] of dir.entries()) {
            if (hidden(name)) continue;
            if (handle.kind === "directory") await walk(handle, `${prefix}${name}/`, found);
            else found.push(prefix + name);
        }
        return found;
    }
    return {
        async read(path) {
            const parts = split(path), name = parts.pop(), dir = await folder(parts);
            const handle = dir && await ifThere(dir.getFileHandle(name));
            return handle && new Uint8Array(await (await handle.getFile()).arrayBuffer());
        },
        async list(path) {
            const dir = await folder(split(path));
            return dir ? (await walk(dir, path, [])).sort() : [];
        },
        async write(path, data) {
            const parts = split(path), name = parts.pop();
            const handle = await (await folder(parts, true)).getFileHandle(name, { create: true });
            const stream = await handle.createWritable();       // the file is only replaced when this closes
            try { await stream.write(data); } catch (error) { await stream.abort().catch(() => {}); throw error; }
            await stream.close();
        },
        async remove(path) {
            const parts = split(path), name = parts.pop();
            await (await folder(parts))?.removeEntry(name);
        },
        /** Removes a folder that has no files left, apart from the Finder's own. */
        async prune(path) {
            const parts = split(path), name = parts.pop(), parent = await folder(parts);
            const dir = parent && await ifThere(parent.getDirectoryHandle(name));
            if (dir && !(await walk(dir, "", [])).length) await parent.removeEntry(name, { recursive: true });
        },
    };
}

/** The files of an <input webkitdirectory>, for browsers that can't write to a folder. */
export function pickedTree(files, top) {
    const all = new Map();
    for (const file of files) {
        const parts = file.webkitRelativePath.split("/"), at = parts.indexOf(top);
        if (at >= 0 && !hidden(file.name)) all.set(parts.slice(at + 1).join("/"), file);
    }
    return {
        read: async (path) => all.has(path) ? new Uint8Array(await all.get(path).arrayBuffer()) : null,
        list: async (path) => [...all.keys()].filter((name) => name.startsWith(path)).sort(),
    };
}
