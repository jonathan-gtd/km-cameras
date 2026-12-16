// Décompile les fonctions nommées en arguments (après le fichier de sortie).
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DecompNoms extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    for (int i = 1; i < a.length; i++) {
      boolean vu = false;
      for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
        if (!f.getName().equals(a[i]) || f.isThunk()) continue;
        vu = true;
        DecompileResults r = di.decompileFunction(f, 120, monitor);
        pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint());
        pw.println(r.getDecompiledFunction() != null ? r.getDecompiledFunction().getC() : "// échec");
      }
      if (!vu) pw.println("// absente : " + a[i]);
    }
    pw.close();
  }
}
