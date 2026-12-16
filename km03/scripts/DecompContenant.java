// Décompile les fonctions qui contiennent les adresses données.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DecompContenant extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    for (int i = 1; i < a.length; i++) {
      Function f = getFunctionContaining(toAddr(a[i]));
      if (f == null) { pw.println("// pas de fonction à " + a[i]); continue; }
      DecompileResults r = di.decompileFunction(f, 120, monitor);
      pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint() + " (contient " + a[i] + ")");
      pw.println(r.getDecompiledFunction() != null ? r.getDecompiledFunction().getC() : "// échec");
    }
    pw.close();
  }
}
