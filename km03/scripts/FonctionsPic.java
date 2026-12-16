// Crée une fonction à chaque « lui gp, … » (début de fonction en code MIPS PIC) et fixe gp.
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.lang.*;
import ghidra.program.model.mem.*;
import java.math.BigInteger;

public class FonctionsPic extends GhidraScript {
  public void run() throws Exception {
    long gp = Long.decode(getScriptArgs()[0]);
    Memory m = currentProgram.getMemory();
    AddressSetView tout = m.getLoadedAndInitializedAddressSet();
    Register rgp = currentProgram.getRegister("gp");
    int n = 0;
    for (AddressRange r : tout) {
      for (Address a = r.getMinAddress(); a.compareTo(r.getMaxAddress()) < 0; a = a.add(4)) {
        int w = m.getInt(a);
        if ((w >>> 16) == 0x3c1c) {
          disassemble(a);
          if (getFunctionAt(a) == null && createFunction(a, null) != null) n++;
        }
      }
      currentProgram.getProgramContext().setValue(rgp, r.getMinAddress(), r.getMaxAddress(), BigInteger.valueOf(gp));
    }
    println("fonctions créées : " + n);
  }
}
