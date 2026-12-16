// Décompile les fonctions qui référencent des chaînes contenant les motifs donnés en arguments.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.data.*;
import ghidra.program.model.symbol.*;
import java.util.*;
import java.io.*;

public class DecompParChaines extends GhidraScript {
  public void run() throws Exception {
    String[] args = getScriptArgs();
    String sortie = args[0];
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    Set<Function> faites = new LinkedHashSet<>();
    PrintWriter pw = new PrintWriter(new FileWriter(sortie));
    for (Data d : currentProgram.getListing().getDefinedData(true)) {
      if (!(d.getValue() instanceof String)) continue;
      String s = (String) d.getValue();
      for (int i = 1; i < args.length; i++) {
        if (!s.contains(args[i])) continue;
        for (Reference r : getReferencesTo(d.getAddress())) {
          Function f = getFunctionContaining(r.getFromAddress());
          if (f == null || faites.contains(f)) continue;
          faites.add(f);
          DecompileResults res = di.decompileFunction(f, 60, monitor);
          pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint() + "  (chaîne : " + s.trim() + ")");
          pw.println(res.getDecompiledFunction() != null ? res.getDecompiledFunction().getC() : "// échec");
        }
      }
    }
    pw.close();
  }
}
