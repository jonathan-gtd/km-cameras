// Décompile les fonctions aux adresses données (hex) ; sortie dans le premier argument.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;
public class DecompAdresses extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    for (int i = 1; i < a.length; i++) {
      Function f = getFunctionAt(toAddr(a[i]));
      if (f == null) { pw.println("// pas de fonction à " + a[i]); continue; }
      pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint());
      pw.println(di.decompileFunction(f, 60, monitor).getDecompiledFunction().getC());
      for (Function c : f.getCallingFunctions(monitor)) pw.println("//   appelée par " + c.getName());
    }
    pw.close();
  }
}
