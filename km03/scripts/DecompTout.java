// Décompile toutes les fonctions du programme dans le fichier donné.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DecompTout extends GhidraScript {
  public void run() throws Exception {
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(getScriptArgs()[0]));
    for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
      DecompileResults r = di.decompileFunction(f, 60, monitor);
      pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint());
      pw.println(r.getDecompiledFunction() != null ? r.getDecompiledFunction().getC() : "// échec");
    }
    pw.close();
  }
}
