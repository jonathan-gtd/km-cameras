// Décompile les fonctions qui appellent les symboles (importés ou non) donnés.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.address.*;
import java.util.*;
import java.io.*;

public class DecompAppelants extends GhidraScript {
  public void run() throws Exception {
    String[] a = getScriptArgs();
    DecompInterface di = new DecompInterface(); di.openProgram(currentProgram);
    PrintWriter pw = new PrintWriter(new FileWriter(a[0]));
    Set<Function> faites = new LinkedHashSet<>();
    for (int i = 1; i < a.length; i++) {
      for (Symbol s : currentProgram.getSymbolTable().getSymbols(a[i])) {
        List<Address> cibles = new ArrayList<>(); cibles.add(s.getAddress());
        Function th = getFunctionAt(s.getAddress());
        if (th != null) for (Function t : currentProgram.getFunctionManager().getFunctions(true))
          if (t.isThunk() && t.getThunkedFunction(true) == th) cibles.add(t.getEntryPoint());
        for (Address c : cibles) for (Reference r : getReferencesTo(c)) {
          Function f = getFunctionContaining(r.getFromAddress());
          if (f == null || !faites.add(f)) continue;
          DecompileResults res = di.decompileFunction(f, 120, monitor);
          pw.println("// ===== " + f.getName() + " @ " + f.getEntryPoint() + " (appelle " + a[i] + ")");
          pw.println(res.getDecompiledFunction() != null ? res.getDecompiledFunction().getC() : "// échec");
        }
      }
    }
    pw.close();
  }
}
