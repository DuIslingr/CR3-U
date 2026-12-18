// Headless post-script: writes every function's decompiled C to <out>/decomp.c and a list of
// functions (entry, size, name, calls out) to <out>/functions.tsv.
// Usage: ghidra-analyzeHeadless ... -postScript ExportDecomp.java <out dir>
//@category ChaosRings

import java.io.File;
import java.io.IOException;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Locale;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class ExportDecomp extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        File out = new File(args.length > 0 ? args[0] : ".");
        out.mkdirs();

        int total = currentProgram.getFunctionManager().getFunctionCount(), done = 0, failed = 0;
        // (written beside as .part and put in place only once whole: PrintWriter keeps a full disk to itself)
        File cPart = new File(out, "decomp.c.part"), tPart = new File(out, "functions.tsv.part");
        // (the decompiler and both writers made inside the try: one that can't be opened still closes
        // the other and disposes the decompiler)
        DecompInterface ifc = new DecompInterface();
        PrintWriter c = null, t = null;
        try {
            DecompileOptions opts = new DecompileOptions();
            ifc.setOptions(opts);
            ifc.toggleCCode(true);
            ifc.toggleSyntaxTree(false);
            ifc.setSimplificationStyle("decompile");
            if (!ifc.openProgram(currentProgram)) throw new Exception("decompiler: " + ifc.getLastMessage());
            c = new PrintWriter(cPart, "UTF-8");
            t = new PrintWriter(tPart, "UTF-8");
            c.printf(Locale.ROOT, "// %s: Ghidra %s decompilation, %d functions%n%n", currentProgram.getName(),
                     getGhidraVersion(), total);
            t.println("entry\tsize\tname\tthunk\tcalls");
            FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
            while (it.hasNext() && !monitor.isCancelled()) {
                Function f = it.next();
                StringBuilder calls = new StringBuilder();
                for (Function g : f.getCalledFunctions(monitor)) {
                    if (calls.length() > 0) calls.append(',');
                    calls.append(g.getName());
                }
                t.printf(Locale.ROOT, "%s\t%d\t%s\t%s\t%s%n", f.getEntryPoint(), f.getBody().getNumAddresses(), f.getName(),
                         f.isThunk() ? "thunk" : "", calls);
                if (f.isThunk() || f.isExternal()) continue;
                DecompileResults r = ifc.decompileFunction(f, 120, monitor);
                c.printf("// ---- %s @ %s%n", f.getName(), f.getEntryPoint());
                if (r != null && r.decompileCompleted() && r.getDecompiledFunction() != null) {
                    c.println(r.getDecompiledFunction().getC());
                } else {
                    c.printf("// decompile failed: %s%n%n", r == null ? "?" : r.getErrorMessage());
                    ++failed;
                }
                if (++done % 500 == 0) println(String.format("decompiled %d / %d", done, total));
            }
        } finally {
            if (c != null) c.close();
            if (t != null) t.close();
            ifc.dispose();
        }
        if (c.checkError() || t.checkError()) throw new IOException("ExportDecomp: writing " + out + " failed");
        if (monitor.isCancelled()) throw new IOException("ExportDecomp: cancelled, " + out + " left as it was");
        Files.move(cPart.toPath(), new File(out, "decomp.c").toPath(), StandardCopyOption.REPLACE_EXISTING);
        Files.move(tPart.toPath(), new File(out, "functions.tsv").toPath(), StandardCopyOption.REPLACE_EXISTING);
        println(String.format("ExportDecomp: %d functions decompiled, %d failed -> %s", done, failed, out));
    }
}
