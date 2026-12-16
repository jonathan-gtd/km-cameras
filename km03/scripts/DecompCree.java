// Crée (en mémoire) une fonction à chaque adresse donnée puis la décompile.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.address.*;
import java.io.*;

public class DecompCree extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    for (int i = 1; i < a.length; i++) {
      Address ad = toAddr(a[i]);
      disassemble(ad);
      Function f = getFunctionAt(ad);
      if (f == null) f = createFunction(ad, null);
      if (f == null) { pw.println("// échec à " + a[i]); continue; }
      DecompileResults res = di.decompileFunction(f, 120, monitor);
      pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint());
      pw.println(res.getDecompiledFunction() != null ? res.getDecompiledFunction().getC() : "// échec");
    }
    pw.close();
  }
}
