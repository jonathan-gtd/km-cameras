// Décompile les fonctions qui référencent les adresses données (données ou code).
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.util.*;
import java.io.*;

public class DecompRefs extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    Set<Function> faites = new LinkedHashSet<>();
    for (int i = 1; i < a.length; i++) {
      for (Reference r : getReferencesTo(toAddr(a[i]))) {
        Function f = getFunctionContaining(r.getFromAddress());
        if (f == null || !faites.add(f)) continue;
        DecompileResults res = di.decompileFunction(f, 120, monitor);
        pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint() + " (référence " + a[i] + ")");
        pw.println(res.getDecompiledFunction() != null ? res.getDecompiledFunction().getC() : "// échec");
      }
    }
    pw.close();
  }
}
