// Descompila solo algunas funciones de RivalsofAether.exe, sin el analisis completo (el .exe tiene 90 MB de x86).
// Uso: analyzeHeadless <proyecto> <nombre> -import <exe> -noanalysis -postScript DecompSome.java <nombres.txt> <lista.txt> <salida>
//   nombres.txt: "<hex> <nombre>" por linea (scripts, integradas, runtime): se ponen como etiquetas y firmas.
//   lista.txt:   "<hex> <nombre>" de las funciones a descompilar; cada una sale en <salida>/<nombre>.c
// Las llamadas a funciones sin crear se crean al vuelo (solo para tener su nombre en el pseudocodigo).
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.nio.file.*;
import java.util.*;

public class DecompSome extends GhidraScript {
    Address A(String h) { return currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(Long.parseLong(h, 16)); }

    Function make(Address a, String name) throws Exception {
        Function f = getFunctionAt(a);
        if (f == null) {
            new DisassembleCommand(a, null, true).applyTo(currentProgram, monitor);
            CreateFunctionCmd c = new CreateFunctionCmd(name, a, null, SourceType.USER_DEFINED);
            c.applyTo(currentProgram, monitor);
            f = getFunctionAt(a);
        }
        if (f != null && name != null && !name.isEmpty()) f.setName(name, SourceType.USER_DEFINED);
        return f;
    }

    @Override
    public void run() throws Exception {
        String[] a = getScriptArgs();
        Map<String, String> names = new HashMap<>();
        for (String l : Files.readAllLines(Paths.get(a[0]))) {
            String[] p = l.trim().split("\\s+");
            if (p.length < 2) continue;
            names.put(p[0].toLowerCase(), p[1]);
            try { createLabel(A(p[0]), p[1], true, SourceType.USER_DEFINED); } catch (Exception e) { }
        }
        File out = new File(a[2]); out.mkdirs();
        DecompInterface di = new DecompInterface();
        DecompileOptions o = new DecompileOptions();
        o.setMaxInstructions(2000000); o.setMaxPayloadMBytes(500);
        di.setOptions(o);
        di.openProgram(currentProgram);
        int ok = 0, fail = 0;
        for (String l : Files.readAllLines(Paths.get(a[1]))) {
            String[] p = l.trim().split("\\s+");
            if (p.length < 2) continue;
            Function f = make(A(p[0]), p[1]);
            if (f == null) { println("sin funcion: " + l); fail++; continue; }
            // las llamadas directas: crear la funcion destino para que salga con nombre
            for (Instruction ins : currentProgram.getListing().getInstructions(f.getBody(), true)) {
                if (!ins.getFlowType().isCall()) continue;
                for (Address t : ins.getFlows()) {
                    if (getFunctionAt(t) == null) { String n = names.get(Long.toHexString(t.getOffset())); try { make(t, n); } catch (Exception e) { } }
                }
            }
            DecompileResults r = di.decompileFunction(f, 3600, monitor);
            try (PrintWriter pw = new PrintWriter(new File(out, p[1] + ".c"), "UTF-8")) {
                if (r != null && r.decompileCompleted()) { pw.println(r.getDecompiledFunction().getC()); ok++; }
                else { pw.println("// FALLO: " + (r == null ? "null" : r.getErrorMessage())); fail++; }
            }
            println("hecho " + p[1]);
        }
        println("descompiladas " + ok + ", fallos " + fail);
    }
}
