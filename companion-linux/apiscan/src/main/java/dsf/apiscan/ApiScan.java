package dsf.apiscan;

import org.objectweb.asm.*;
import org.objectweb.asm.signature.SignatureReader;
import org.objectweb.asm.signature.SignatureVisitor;
import org.objectweb.asm.tree.*;

import java.io.*;
import java.nio.file.*;
import java.util.*;
import java.util.jar.*;

/**
 * Which Android API does DS-Forever's companion use? Reads the class files of the companion (and its tests) compiled against the
 * real android.jar (:androidref) and lists every android.* class and member they reach: direct references, members inherited
 * through the companion's own classes, overrides of framework methods, and the closure a Java compiler needs (outer classes,
 * superclasses, abstract methods, enum constants, the types in each member's signature).
 *
 * Writes api-used.txt (the list, committed: a diff after an upstream bump shows the new API) and, for every used top-level class
 * that shim/src/main/java does not implement by hand, a generated skeleton in shim/src/gen/java whose bodies throw
 * "shim: not implemented" (the parity tests find them).
 *
 *   ApiScan --android <android.jar> --classes <dir>[:<dir>...] --handwritten <dir> --gen <dir> --report <file>
 */
public final class ApiScan {
    private final Map<String, ClassNode> android = new HashMap<>();
    private final Map<String, ClassNode> app = new HashMap<>();
    /** used android classes (internal names) -> used members ("name desc", fields as "name:desc") */
    private final TreeMap<String, TreeSet<String>> used = new TreeMap<>();

    public static void main(String[] a) throws Exception {
        Map<String, String> o = new HashMap<>();
        for (int i = 0; i + 1 < a.length; i += 2) o.put(a[i], a[i + 1]);
        ApiScan s = new ApiScan();
        s.loadJar(new File(o.get("--android")));
        for (String d : o.get("--classes").split(":")) s.loadDir(Paths.get(d));
        s.scan();
        if (o.containsKey("--sources")) for (String d : o.get("--sources").split(":")) s.scanSources(Paths.get(d));
        s.close();
        s.report(Paths.get(o.get("--report")));
        if (o.containsKey("--gen")) s.generate(Paths.get(o.get("--handwritten")), Paths.get(o.get("--gen")));
    }

    // ---------------------------------------------------------------- loading
    private void loadJar(File jar) throws IOException {
        try (JarFile j = new JarFile(jar)) {
            for (Enumeration<JarEntry> e = j.entries(); e.hasMoreElements(); ) {
                JarEntry en = e.nextElement();
                if (!en.getName().endsWith(".class")) continue;
                try (InputStream in = j.getInputStream(en)) {
                    ClassNode cn = new ClassNode();
                    new ClassReader(in.readAllBytes()).accept(cn, ClassReader.SKIP_CODE | ClassReader.SKIP_DEBUG);
                    android.put(cn.name, cn);
                }
            }
        }
    }

    private void loadDir(Path dir) throws IOException {
        if (!Files.isDirectory(dir)) return;
        try (var w = Files.walk(dir)) {
            for (Path p : (Iterable<Path>) w.filter(f -> f.toString().endsWith(".class"))::iterator) {
                ClassNode cn = new ClassNode();
                new ClassReader(Files.readAllBytes(p)).accept(cn, 0);
                app.put(cn.name, cn);
            }
        }
    }

    private static boolean isAndroidName(String n) { return n.startsWith("android/"); }
    private boolean isAndroid(String n) { return isAndroidName(n) && android.containsKey(n); }

    // ---------------------------------------------------------------- scanning
    private void useClass(String internal) {
        if (internal == null) return;
        while (internal.startsWith("[")) internal = internal.substring(1);
        if (internal.startsWith("L") && internal.endsWith(";")) internal = internal.substring(1, internal.length() - 1);
        if (isAndroid(internal)) used.computeIfAbsent(internal, k -> new TreeSet<>());
    }

    private void useType(Type t) {
        switch (t.getSort()) {
            case Type.ARRAY -> useType(t.getElementType());
            case Type.OBJECT -> useClass(t.getInternalName());
            case Type.METHOD -> { useType(t.getReturnType()); for (Type p : t.getArgumentTypes()) useType(p); }
            default -> { }
        }
    }

    private void useDesc(String desc) { if (desc != null) useType(desc.startsWith("(") ? Type.getMethodType(desc) : Type.getType(desc)); }

    private void useMember(String owner, String name, String desc, boolean field) {
        if (owner.startsWith("[")) return;   // clone() on arrays
        String decl = field ? declaringField(owner, name, desc) : declaringMethod(owner, name, desc);
        if (decl != null && isAndroid(decl)) {
            used.computeIfAbsent(decl, k -> new TreeSet<>()).add(field ? name + ":" + desc : name + desc);
            useDesc(desc);
        }
    }

    private ClassNode node(String n) { ClassNode c = app.get(n); return c != null ? c : android.get(n); }

    private String declaringMethod(String owner, String name, String desc) {
        ClassNode c = node(owner);
        if (c == null) return null;
        for (MethodNode m : c.methods) if (m.name.equals(name) && m.desc.equals(desc)) return owner;
        if (name.equals("<init>")) return null;
        if (c.superName != null) { String d = declaringMethod(c.superName, name, desc); if (d != null) return d; }
        for (String i : c.interfaces) { String d = declaringMethod(i, name, desc); if (d != null) return d; }
        return null;
    }

    private String declaringField(String owner, String name, String desc) {
        ClassNode c = node(owner);
        if (c == null) return null;
        for (FieldNode f : c.fields) if (f.name.equals(name) && f.desc.equals(desc)) return owner;
        for (String i : c.interfaces) { String d = declaringField(i, name, desc); if (d != null) return d; }
        if (c.superName != null) return declaringField(c.superName, name, desc);
        return null;
    }

    private void useAnnotations(List<AnnotationNode> l) { if (l != null) for (AnnotationNode a : l) useDesc(a.desc); }

    private void useHandle(Handle h) {
        useClass(h.getOwner());
        useMember(h.getOwner(), h.getName(), h.getDesc(), h.getTag() <= Opcodes.H_PUTSTATIC);
    }

    private void useConst(Object c) {
        if (c instanceof Type t) useType(t);
        else if (c instanceof Handle h) useHandle(h);
        else if (c instanceof ConstantDynamic cd) { useDesc(cd.getDescriptor()); useHandle(cd.getBootstrapMethod()); }
    }

    /**
     * The framework's abstract methods a companion class must implement itself: those its framework supertypes declare abstract
     * and no framework class between them implements (an Activity subclass needs none of Context's, a BaseAdapter all of Adapter's).
     */
    private void abstractsToImplement(ClassNode c) {
        Map<String, String> abs = new HashMap<>();   // name+desc -> declaring framework type
        Set<String> impl = new HashSet<>();
        Deque<String> todo = new ArrayDeque<>();
        if (c.superName != null) todo.add(c.superName);
        todo.addAll(c.interfaces);
        Set<String> seen = new HashSet<>();
        while (!todo.isEmpty()) {
            String n = todo.poll();
            if (!seen.add(n)) continue;
            ClassNode s = node(n);
            if (s == null) continue;
            for (MethodNode m : s.methods) {
                if ((m.access & (Opcodes.ACC_STATIC | Opcodes.ACC_PRIVATE)) != 0 || m.name.startsWith("<")) continue;
                if ((m.access & Opcodes.ACC_ABSTRACT) != 0) { if (isAndroid(n)) abs.putIfAbsent(m.name + m.desc, n); }
                else impl.add(m.name + m.desc);
            }
            if (s.superName != null) todo.add(s.superName);
            todo.addAll(s.interfaces);
        }
        for (Map.Entry<String, String> e : abs.entrySet()) if (!impl.contains(e.getKey())) {
            used.computeIfAbsent(e.getValue(), k -> new TreeSet<>()).add(e.getKey());
            useDesc(e.getKey().substring(e.getKey().indexOf('(')));
        }
    }

    private void scan() {
        for (ClassNode c : app.values()) abstractsToImplement(c);
        for (ClassNode c : app.values()) {
            useClass(c.superName);
            for (String i : c.interfaces) useClass(i);
            useAnnotations(c.visibleAnnotations); useAnnotations(c.invisibleAnnotations);
            for (FieldNode f : c.fields) { useDesc(f.desc); useAnnotations(f.visibleAnnotations); }
            for (MethodNode m : c.methods) {
                useDesc(m.desc);
                useAnnotations(m.visibleAnnotations); useAnnotations(m.invisibleAnnotations);
                if (m.exceptions != null) for (String e : m.exceptions) useClass(e);
                // an override of a framework method (onDraw, onTouchEvent, ...): the shim must declare it
                if ((m.access & (Opcodes.ACC_STATIC | Opcodes.ACC_PRIVATE)) == 0 && !m.name.startsWith("<")) overrides(c, m);
                if (m.tryCatchBlocks != null) for (TryCatchBlockNode t : m.tryCatchBlocks) useClass(t.type);
                for (AbstractInsnNode in : m.instructions) {
                    if (in instanceof MethodInsnNode mi) { useClass(mi.owner); useDesc(mi.desc); useMember(mi.owner, mi.name, mi.desc, false); }
                    else if (in instanceof FieldInsnNode fi) { useClass(fi.owner); useDesc(fi.desc); useMember(fi.owner, fi.name, fi.desc, true); }
                    else if (in instanceof TypeInsnNode ti) useClass(ti.desc);
                    else if (in instanceof LdcInsnNode li) useConst(li.cst);
                    else if (in instanceof MultiANewArrayInsnNode ma) useDesc(ma.desc);
                    else if (in instanceof InvokeDynamicInsnNode id) {
                        useDesc(id.desc); useHandle(id.bsm);
                        for (Object arg : id.bsmArgs) useConst(arg);
                        // a lambda for a framework interface (SAM): the interface method it implements
                        if (id.bsm.getOwner().equals("java/lang/invoke/LambdaMetafactory") && id.bsmArgs.length > 0 && id.bsmArgs[0] instanceof Type sam) {
                            String itf = Type.getMethodType(id.desc).getReturnType().getInternalName();
                            useMember(itf, id.name, sam.getDescriptor(), false);
                        }
                    }
                }
            }
        }
    }

    private void overrides(ClassNode c, MethodNode m) {
        Deque<String> todo = new ArrayDeque<>();
        if (c.superName != null) todo.add(c.superName);
        todo.addAll(c.interfaces);
        Set<String> seen = new HashSet<>();
        while (!todo.isEmpty()) {
            String n = todo.poll();
            if (!seen.add(n)) continue;
            ClassNode s = node(n);
            if (s == null) continue;
            if (isAndroid(n)) for (MethodNode sm : s.methods)
                if (sm.name.equals(m.name) && sm.desc.equals(m.desc) && (sm.access & (Opcodes.ACC_PRIVATE | Opcodes.ACC_STATIC)) == 0) {
                    used.computeIfAbsent(n, k -> new TreeSet<>()).add(m.name + m.desc);
                    useDesc(m.desc);
                }
            if (s.superName != null) todo.add(s.superName);
            todo.addAll(s.interfaces);
        }
    }

    // ---------------------------------------------------------------- closure
    private static String outerOf(String n) { int i = n.lastIndexOf('$'); return i < 0 ? null : n.substring(0, i); }

    private void useSignature(String sig) {
        if (sig == null) return;
        new SignatureReader(sig).accept(new SignatureVisitor(Opcodes.ASM9) {
            @Override public void visitClassType(String name) { useClass(name); }
            @Override public void visitInnerClassType(String name) { }
        });
    }

    private void close() {
        boolean grew = true;
        while (grew) {
            int before = size();
            for (String n : new ArrayList<>(used.keySet())) {
                ClassNode c = android.get(n);
                TreeSet<String> ms = used.get(n);
                if (outerOf(n) != null) useClass(outerOf(n));
                for (String s = c.superName; s != null && isAndroid(s); s = android.get(s).superName) useClass(s);
                useSignature(c.signature);
                boolean abs = (c.access & (Opcodes.ACC_ABSTRACT | Opcodes.ACC_INTERFACE)) != 0;
                boolean isEnum = (c.access & Opcodes.ACC_ENUM) != 0;
                for (MethodNode m : c.methods) {
                    if ((m.access & Opcodes.ACC_ABSTRACT) != 0 && abs && Boolean.FALSE) ms.add(m.name + m.desc);
                }
                for (FieldNode f : c.fields) if (isEnum && (f.access & Opcodes.ACC_ENUM) != 0) ms.add(f.name + ":" + f.desc);
                if (!abs && !isEnum) jdkInterfaceMethods(n, c, ms);
                // a constructor chains to the super constructor with the same arguments: keep that one too
                if (c.superName != null && isAndroid(c.superName) && !isEnum) {
                    for (String m : new ArrayList<>(ms)) if (m.startsWith("<init>")) {
                        for (MethodNode sm : android.get(c.superName).methods)
                            if ((sm.name + sm.desc).equals(m) && (sm.access & (Opcodes.ACC_PUBLIC | Opcodes.ACC_PROTECTED)) != 0)
                                used.computeIfAbsent(c.superName, k -> new TreeSet<>()).add(m);
                    }
                }
                boolean annot = (c.access & Opcodes.ACC_ANNOTATION) != 0;
                for (MethodNode m : c.methods) {
                    if (annot) { ms.add(m.name + m.desc); continue; }   // annotation elements (SuppressLint's value)
                    // a framework class's own implementation of a member used in one of its supertypes (ViewGroup's
                    // requestDisallowInterceptTouchEvent for ViewParent's): without it a subclass would have to implement it
                    if ((m.access & (Opcodes.ACC_STATIC | Opcodes.ACC_PRIVATE | Opcodes.ACC_ABSTRACT | Opcodes.ACC_SYNTHETIC)) != 0 || m.name.startsWith("<")) continue;
                    if (ms.contains(m.name + m.desc)) continue;
                    if (usedInSupertype(c, m.name + m.desc)) ms.add(m.name + m.desc);
                }
                // inlined constants leave no reference: keep every constant of a used class
                for (FieldNode f : c.fields) if (f.value != null && (f.access & Opcodes.ACC_PUBLIC) != 0 && sourceWords.contains(f.name)) ms.add(f.name + ":" + f.desc);
                // Kotlin's property syntax (paint.color = x) needs the getter even when only the setter is called, and vice versa
                for (String m : new ArrayList<>(ms)) {
                    if (m.indexOf(':') >= 0) continue;
                    String name = m.substring(0, m.indexOf('('));
                    String prop = name.startsWith("set") || name.startsWith("get") ? name.substring(3) : name.startsWith("is") ? name.substring(2) : null;
                    if (prop == null || prop.isEmpty()) continue;
                    for (MethodNode mn : c.methods) {
                        if ((mn.access & Opcodes.ACC_PUBLIC) == 0 || (mn.access & Opcodes.ACC_SYNTHETIC) != 0) continue;
                        String desc = mn.desc;
                        if ((mn.name.equals("get" + prop) || mn.name.equals("is" + prop)) && desc.startsWith("()")) ms.add(mn.name + desc);
                        if (mn.name.equals("set" + prop) && Type.getArgumentTypes(desc).length == 1) ms.add(mn.name + desc);
                    }
                }
                for (String m : ms) {
                    int colon = m.indexOf(':');
                    if (colon >= 0) {
                        FieldNode f = field(c, m.substring(0, colon), m.substring(colon + 1));
                        useDesc(f.desc); useSignature(f.signature);
                    } else {
                        MethodNode mn = method(c, m);
                        useDesc(mn.desc); useSignature(mn.signature);
                        if (mn.exceptions != null) for (String e : mn.exceptions) useClass(e);
                    }
                }
            }
            grew = size() != before;
        }
    }

    /** a concrete framework class implementing a JDK interface (Comparable, CharSequence, Closeable...) keeps the methods doing it */
    private void jdkInterfaceMethods(String n, ClassNode c, TreeSet<String> ms) {
        Deque<String> todo = new ArrayDeque<>();
        for (String s = n; s != null && isAndroid(s); s = android.get(s).superName) todo.addAll(android.get(s).interfaces);
        Set<String> seen = new HashSet<>();
        while (!todo.isEmpty()) {
            String i = todo.poll();
            if (!seen.add(i) || isAndroidName(i)) continue;
            ClassNode ic = jdk(i);
            if (ic == null) continue;
            todo.addAll(ic.interfaces);
            for (MethodNode am : ic.methods) {
                if ((am.access & Opcodes.ACC_ABSTRACT) == 0) continue;
                int argc = Type.getArgumentTypes(am.desc).length;
                for (String s = n; s != null && isAndroid(s); s = android.get(s).superName) {
                    boolean found = false;
                    for (MethodNode m : android.get(s).methods)
                        if (m.name.equals(am.name) && Type.getArgumentTypes(m.desc).length == argc && (m.access & (Opcodes.ACC_SYNTHETIC | Opcodes.ACC_BRIDGE | Opcodes.ACC_STATIC)) == 0) {
                            used.get(s).add(m.name + m.desc);
                            found = true;
                        }
                    if (found) break;
                    useClass(s);
                }
            }
        }
    }

    private final Map<String, ClassNode> jdkCache = new HashMap<>();
    private ClassNode jdk(String n) {
        return jdkCache.computeIfAbsent(n, k -> {
            try (InputStream in = ClassLoader.getSystemResourceAsStream(k + ".class")) {
                if (in == null) return null;
                ClassNode cn = new ClassNode(); new ClassReader(in.readAllBytes()).accept(cn, ClassReader.SKIP_CODE); return cn;
            } catch (IOException e) { return null; }
        });
    }

    /**
     * Kotlin inlines framework constants (Paint.ANTI_ALIAS_FLAG, OpenableColumns.DISPLAY_NAME), so a class used only for its constants
     * leaves no trace in the class files: the sources' imports, qualified names and Outer.Inner names find those.
     */
    private void scanSources(Path dir) throws IOException {
        if (!Files.isDirectory(dir)) return;
        java.util.regex.Pattern imp = java.util.regex.Pattern.compile("(?m)^import\\s+(android\\.[\\w.]+?)(\\.\\*)?\\s*$");
        java.util.regex.Pattern qual = java.util.regex.Pattern.compile("\\b(android(?:\\.[a-z]\\w*)*)((?:\\.[A-Z]\\w*)(?:\\.\\w+)*)");
        java.util.regex.Pattern word = java.util.regex.Pattern.compile("\\b([A-Z]\\w*)((?:\\.\\w+)*)");
        try (var w = Files.walk(dir)) {
            for (Path p : (Iterable<Path>) w.filter(f -> f.toString().endsWith(".kt") || f.toString().endsWith(".java"))::iterator) {
                String text = Files.readString(p);
                var wm = java.util.regex.Pattern.compile("\\b[A-Za-z_]\\w*").matcher(text);
                while (wm.find()) sourceWords.add(wm.group());
                List<String> pkgs = new ArrayList<>();
                Map<String, String> imported = new HashMap<>();   // simple name -> internal
                var m = imp.matcher(text);
                while (m.find()) {
                    String name = m.group(1);
                    if (m.group(2) != null) { pkgs.add(name.replace('.', '/')); continue; }
                    String internal = resolveDotted(name);
                    if (internal != null) { useClass(internal); imported.put(internal.substring(internal.lastIndexOf('/') + 1).replaceAll(".*\\$", ""), internal); }
                }
                m = qual.matcher(text);
                while (m.find()) { String internal = resolveDotted(m.group(1) + m.group(2)); if (internal != null) useClass(internal); }
                m = word.matcher(text);
                while (m.find()) {
                    String first = m.group(1);
                    String base = imported.get(first);
                    if (base == null) for (String pk : pkgs) if (isAndroid(pk + "/" + first)) { base = pk + "/" + first; break; }
                    if (base == null) continue;
                    useClass(base);
                    for (String part : m.group(2).isEmpty() ? new String[0] : m.group(2).substring(1).split("\\.")) {
                        if (!isAndroid(base + "$" + part)) break;
                        base = base + "$" + part; useClass(base);
                    }
                }
            }
        }
    }

    /** every identifier in the sources: a constant is kept when its name appears (Kotlin inlines them) */
    private final Set<String> sourceWords = new HashSet<>();

    /** android.view.View.MeasureSpec (maybe followed by a member) -> android/view/View$MeasureSpec */
    private String resolveDotted(String dotted) {
        String[] parts = dotted.split("\\.");
        String found = null;
        StringBuilder cur = new StringBuilder();
        boolean inClass = false;
        for (String part : parts) {
            if (cur.length() > 0) cur.append(inClass ? '$' : '/');
            cur.append(part);
            if (isAndroid(cur.toString())) { found = cur.toString(); inClass = true; }
            else if (inClass) break;
        }
        return found;
    }

    private boolean usedInSupertype(ClassNode c, String nameDesc) {
        Deque<String> todo = new ArrayDeque<>();
        if (c.superName != null) todo.add(c.superName);
        todo.addAll(c.interfaces);
        Set<String> seen = new HashSet<>();
        while (!todo.isEmpty()) {
            String n = todo.poll();
            if (!seen.add(n) || !isAndroid(n)) continue;
            TreeSet<String> u = used.get(n);
            if (u != null && u.contains(nameDesc)) return true;
            ClassNode s = android.get(n);
            if (s.superName != null) todo.add(s.superName);
            todo.addAll(s.interfaces);
        }
        return false;
    }

    private int size() { int s = used.size(); for (TreeSet<String> v : used.values()) s += v.size(); return s; }

    private static FieldNode field(ClassNode c, String name, String desc) {
        for (FieldNode f : c.fields) if (f.name.equals(name) && f.desc.equals(desc)) return f;
        throw new IllegalStateException(c.name + "." + name);
    }

    private static MethodNode method(ClassNode c, String nameDesc) {
        for (MethodNode m : c.methods) if ((m.name + m.desc).equals(nameDesc)) return m;
        throw new IllegalStateException(c.name + "." + nameDesc);
    }

    // ---------------------------------------------------------------- report
    private void report(Path out) throws IOException {
        StringBuilder sb = new StringBuilder();
        sb.append("# Android API used by DS-Forever's companion and its tests (apiscan; regenerate after an upstream bump)\n");
        int members = 0;
        for (Map.Entry<String, TreeSet<String>> e : used.entrySet()) {
            sb.append(e.getKey().replace('/', '.')).append('\n');
            for (String m : e.getValue()) { sb.append("    ").append(m).append('\n'); members++; }
        }
        sb.append("# ").append(used.size()).append(" classes, ").append(members).append(" members\n");
        Files.writeString(out, sb.toString());
        System.out.println(used.size() + " classes, " + members + " members -> " + out);
    }

    // ---------------------------------------------------------------- generation
    private final Set<String> handwritten = new HashSet<>();

    private void generate(Path handwritten, Path gen) throws IOException {
        for (String n : used.keySet()) if (Files.isRegularFile(handwritten.resolve(Paths.get((outerOf(n) == null ? n : n.substring(0, n.indexOf('$'))) + ".java")))) this.handwritten.add(n);
        if (Files.isDirectory(gen)) try (var w = Files.walk(gen)) {
            w.sorted(Comparator.reverseOrder()).forEach(p -> p.toFile().delete());
        }
        int files = 0, skipped = 0;
        for (String n : used.keySet()) {
            if (outerOf(n) != null) continue;
            Path rel = Paths.get(n + ".java");
            if (Files.isRegularFile(handwritten.resolve(rel))) { skipped++; continue; }
            StringBuilder sb = new StringBuilder();
            String pkg = n.substring(0, n.lastIndexOf('/')).replace('/', '.');
            sb.append("// GENERATED by apiscan from the Android API the companion uses: do not edit; implement the class by hand in\n");
            sb.append("// shim/src/main/java instead (it then replaces this file).\n");
            sb.append("package ").append(pkg).append(";\n\n");
            emitClass(sb, n, "");
            Path p = gen.resolve(rel);
            Files.createDirectories(p.getParent());
            Files.writeString(p, sb.toString());
            files++;
        }
        System.out.println(files + " generated, " + skipped + " hand-written");
    }

    private static String src(String internal) { return internal.replace('/', '.').replace('$', '.'); }

    private static String simple(String internal) { String s = internal.substring(internal.lastIndexOf('/') + 1); return s.substring(s.lastIndexOf('$') + 1); }

    private int innerAccess(ClassNode c) {
        for (InnerClassNode ic : c.innerClasses) if (ic.name.equals(c.name)) return ic.access;
        return c.access;
    }

    private void emitClass(StringBuilder sb, String n, String ind) {
        ClassNode c = android.get(n);
        int acc = innerAccess(c);
        boolean itf = (acc & Opcodes.ACC_INTERFACE) != 0, isEnum = (acc & Opcodes.ACC_ENUM) != 0, annot = (acc & Opcodes.ACC_ANNOTATION) != 0;
        boolean nested = outerOf(n) != null;
        sb.append(ind).append(mods(acc & ~(Opcodes.ACC_SYNCHRONIZED), true, nested, itf, isEnum));
        sb.append(annot ? "@interface " : itf ? "interface " : isEnum ? "enum " : "class ").append(simple(n));
        // generics and supertypes
        String typeParams = "", superSig = null; List<String> itfSigs = new ArrayList<>();
        if (c.signature != null) {
            ClassSig cs = new ClassSig(); new SignatureReader(c.signature).accept(cs);
            typeParams = cs.typeParams(); superSig = cs.superType; itfSigs = cs.interfaces;
        } else {
            if (c.superName != null) superSig = src(c.superName);
            for (String i : c.interfaces) itfSigs.add(src(i));
        }
        sb.append(typeParams);
        if (!itf && !isEnum && c.superName != null && !c.superName.equals("java/lang/Object")) {
            String s = c.superName;
            while (s != null && !used.containsKey(s) && isAndroidName(s)) s = android.get(s).superName;
            if (s != null && !s.equals("java/lang/Object")) sb.append(" extends ").append(s.equals(c.superName) ? superSig : src(s));
        }
        List<String> keep = new ArrayList<>();
        for (int k = 0; k < c.interfaces.size(); k++) {
            String i = c.interfaces.get(k);
            if (annot && i.equals("java/lang/annotation/Annotation")) continue;
            if (!isAndroidName(i) || used.containsKey(i)) keep.add(k < itfSigs.size() ? itfSigs.get(k) : src(i));
        }
        if (!keep.isEmpty()) sb.append(itf ? " extends " : " implements ").append(String.join(", ", keep));
        sb.append(" {\n");
        String in = ind + "    ";
        TreeSet<String> ms = used.get(n);
        if (isEnum) {
            List<String> consts = new ArrayList<>();
            for (FieldNode f : c.fields) if ((f.access & Opcodes.ACC_ENUM) != 0) consts.add(f.name);
            sb.append(in).append(String.join(", ", consts)).append(";\n");
        }
        for (String m : ms) {
            int colon = m.indexOf(':');
            if (colon < 0) continue;
            FieldNode f = field(c, m.substring(0, colon), m.substring(colon + 1));
            if (isEnum && (f.access & Opcodes.ACC_ENUM) != 0) continue;
            emitField(sb, in, f, itf);
        }
        boolean hasNoArg = false, anyCtor = false;
        for (String m : ms) if (m.startsWith("<init>")) { anyCtor = true; if (m.equals("<init>()V")) hasNoArg = true; }
        if (!itf && !isEnum && !hasNoArg) {
            // every skeleton gets a no-arg constructor so subclasses (shim or companion) can chain to it
            sb.append(in).append("protected ").append(simple(n)).append("() { }\n");
        }
        for (String m : ms) {
            if (m.indexOf(':') >= 0 || m.startsWith("<clinit>")) continue;
            MethodNode mn = method(c, m);
            if (isEnum && (m.startsWith("values()") || m.startsWith("valueOf(Ljava/lang/String;)"))) continue;
            emitMethod(sb, in, n, mn, itf, isEnum);
        }
        // concrete classes implement the abstract methods their emitted supertypes declare
        if (!itf && (acc & Opcodes.ACC_ABSTRACT) == 0) {
            for (MethodNode am : inheritedAbstract(n)) {
                if (ms.contains(am.name + am.desc)) continue;
                MethodNode copy = new MethodNode(am.access & ~Opcodes.ACC_ABSTRACT, am.name, am.desc, am.signature, am.exceptions == null ? null : am.exceptions.toArray(new String[0]));
                emitMethod(sb, in, n, copy, false, isEnum);
            }
        }
        // nested classes
        for (String other : used.keySet()) if (n.equals(outerOf(other))) { sb.append('\n'); emitClass(sb, other, in); }
        sb.append(ind).append("}\n");
    }

    /** abstract methods emitted in n's supertypes that no emitted class between them implements */
    private List<MethodNode> inheritedAbstract(String n) {
        Map<String, MethodNode> abs = new LinkedHashMap<>();
        Set<String> concrete = new HashSet<>();
        Deque<String> todo = new ArrayDeque<>();
        ClassNode c = android.get(n);
        if (c.superName != null) todo.add(c.superName);
        todo.addAll(c.interfaces);
        Set<String> seen = new HashSet<>();
        List<String> order = new ArrayList<>();
        while (!todo.isEmpty()) {
            String s = todo.poll();
            if (!seen.add(s) || !used.containsKey(s)) continue;
            order.add(s);
            ClassNode sc = android.get(s);
            if (sc.superName != null) todo.add(sc.superName);
            todo.addAll(sc.interfaces);
        }
        for (String s : order) {
            ClassNode sc = android.get(s);
            Set<String> members = new TreeSet<>(used.get(s));
            if (handwritten.contains(s)) for (MethodNode mm : sc.methods) members.add(mm.name + mm.desc);
            for (String m : members) {
                if (m.indexOf(':') >= 0 || m.startsWith("<")) continue;
                MethodNode mn = method(sc, m);
                if ((mn.access & Opcodes.ACC_STATIC) != 0) continue;
                boolean isAbs = (mn.access & Opcodes.ACC_ABSTRACT) != 0;
                if (!concrete.add(m)) continue;          // the nearest declaration decides
                if (isAbs) abs.put(m, mn);
            }
        }
        return new ArrayList<>(abs.values());
    }

    private static String mods(int acc, boolean type, boolean nested, boolean itf, boolean isEnum) {
        StringBuilder s = new StringBuilder();
        if ((acc & Opcodes.ACC_PUBLIC) != 0) s.append("public ");
        else if ((acc & Opcodes.ACC_PROTECTED) != 0) s.append("protected ");
        if (type) {
            if (nested && (acc & Opcodes.ACC_STATIC) != 0 && !itf && !isEnum) s.append("static ");
            if ((acc & Opcodes.ACC_ABSTRACT) != 0 && !itf) s.append("abstract ");
            if ((acc & Opcodes.ACC_FINAL) != 0 && !isEnum) s.append("final ");
        }
        return s.toString();
    }

    private void emitField(StringBuilder sb, String in, FieldNode f, boolean itf) {
        sb.append(in);
        if (!itf) {
            sb.append(mods(f.access, false, false, false, false));
            if ((f.access & Opcodes.ACC_STATIC) != 0) sb.append("static ");
            if ((f.access & Opcodes.ACC_FINAL) != 0) sb.append("final ");
        }
        sb.append(f.signature != null ? typeSig(f.signature) : Type.getType(f.desc).getClassName().replace('$', '.')).append(' ').append(f.name);
        boolean fin = (f.access & Opcodes.ACC_FINAL) != 0 || itf;
        boolean stat = (f.access & Opcodes.ACC_STATIC) != 0 || itf;
        if (f.value != null) sb.append(" = ").append(literal(f.value, f.desc));
        else if (fin && itf) sb.append(" = ").append(nonConstant(Type.getType(f.desc)));
        else if (fin && stat) sb.append("; static { ").append(f.name).append(" = ").append(defaultValue(Type.getType(f.desc))).append("; }");
        else if (fin) sb.append(" = ").append(nonConstant(Type.getType(f.desc)));
        sb.append(";\n");
    }

    private static String literal(Object v, String desc) {
        if (v instanceof String s) {
            StringBuilder b = new StringBuilder("\"");
            for (char ch : s.toCharArray()) {
                if (ch == '"' || ch == '\\') b.append('\\').append(ch);
                else if (ch < 0x20 || ch > 0x7e) b.append(String.format("\\u%04x", (int) ch));
                else b.append(ch);
            }
            return b.append('"').toString();
        }
        switch (desc) {
            case "J": return v + "L";
            case "F": { float f = (Float) v; if (Float.isNaN(f)) return "Float.NaN"; if (Float.isInfinite(f)) return f > 0 ? "Float.POSITIVE_INFINITY" : "Float.NEGATIVE_INFINITY"; return Float.toString(f) + "f"; }
            case "D": { double d = (Double) v; if (Double.isNaN(d)) return "Double.NaN"; if (Double.isInfinite(d)) return d > 0 ? "Double.POSITIVE_INFINITY" : "Double.NEGATIVE_INFINITY"; return Double.toString(d); }
            case "Z": return ((Integer) v) != 0 ? "true" : "false";
            case "C": return "(char) " + v;
            case "B": return "(byte) " + v;
            case "S": return "(short) " + v;
            default: { int i = (Integer) v; return i == Integer.MIN_VALUE ? "Integer.MIN_VALUE" : Integer.toString(i); }
        }
    }

    /** a default that is not a compile-time constant (so no compiler inlines a framework value that only exists at run time) */
    private static String nonConstant(Type t) {
        return switch (t.getSort()) {
            case Type.BOOLEAN -> "Boolean.FALSE.booleanValue()";
            case Type.CHAR -> "Character.valueOf((char) 0).charValue()";
            case Type.BYTE, Type.SHORT, Type.INT -> "(" + t.getClassName() + ") Integer.valueOf(0).intValue()";
            case Type.LONG -> "Long.valueOf(0L).longValue()";
            case Type.FLOAT -> "Float.valueOf(0f).floatValue()";
            case Type.DOUBLE -> "Double.valueOf(0.0).doubleValue()";
            default -> "null";
        };
    }

    private static String defaultValue(Type t) {
        return switch (t.getSort()) {
            case Type.BOOLEAN -> "false";
            case Type.VOID -> "";
            case Type.CHAR -> "(char) 0";
            case Type.BYTE -> "(byte) 0";
            case Type.SHORT -> "(short) 0";
            case Type.INT -> "0";
            case Type.LONG -> "0L";
            case Type.FLOAT -> "0f";
            case Type.DOUBLE -> "0.0";
            default -> "null";
        };
    }

    private void emitMethod(StringBuilder sb, String in, String owner, MethodNode m, boolean itf, boolean isEnum) {
        boolean ctor = m.name.equals("<init>"), stat = (m.access & Opcodes.ACC_STATIC) != 0, abs = (m.access & Opcodes.ACC_ABSTRACT) != 0;
        sb.append(in);
        if (itf) {
            if (stat) sb.append("static ");
            else if (!abs) sb.append("default ");
        } else {
            int acc = m.access;
            if (isEnum && ctor) acc &= ~(Opcodes.ACC_PUBLIC | Opcodes.ACC_PROTECTED);
            sb.append(mods(acc, false, false, false, false));
            if (stat) sb.append("static ");
            if (abs) sb.append("abstract ");
            if ((m.access & Opcodes.ACC_FINAL) != 0) sb.append("final ");
        }
        MethodSig ms = new MethodSig();
        new SignatureReader(m.signature != null ? m.signature : m.desc).accept(ms);
        if (!ms.typeParams().isEmpty()) sb.append(ms.typeParams()).append(' ');
        if (ctor) sb.append(simple(owner));
        else sb.append(ms.ret).append(' ').append(m.name);
        sb.append('(');
        boolean varargs = (m.access & Opcodes.ACC_VARARGS) != 0;
        // a signature can leave out synthetic leading parameters (inner-class ctors, enums): fall back to the descriptor
        List<String> params = ms.params;
        Type[] dp = Type.getArgumentTypes(m.desc);
        if (params.size() != dp.length) { params = new ArrayList<>(); for (Type t : dp) params.add(t.getClassName().replace('$', '.')); }
        for (int i = 0; i < params.size(); i++) {
            if (i > 0) sb.append(", ");
            String p = params.get(i);
            if (varargs && i == params.size() - 1 && p.endsWith("[]")) p = p.substring(0, p.length() - 2) + "...";
            sb.append(p).append(" p").append(i);
        }
        sb.append(')');
        if (m.exceptions != null && !m.exceptions.isEmpty()) {
            List<String> ex = new ArrayList<>(); for (String e : m.exceptions) ex.add(src(e));
            sb.append(" throws ").append(String.join(", ", ex));
        }
        if (abs) { sb.append(";\n"); return; }
        if (ctor) {   // constructing is harmless (what is used then throws); chain to the super constructor taking the same arguments
            ClassNode oc = android.get(owner);
            String sup = oc.superName;
            boolean chain = false;
            if (sup != null && isAndroid(sup) && !isEnum) {
                ClassNode sc = android.get(sup);
                for (MethodNode sm : sc.methods) if (sm.name.equals("<init>") && sm.desc.equals(m.desc) && (sm.access & (Opcodes.ACC_PUBLIC | Opcodes.ACC_PROTECTED)) != 0) chain = true;
            }
            sb.append(" { ");
            if (chain) {
                List<String> a = new ArrayList<>();
                for (int i = 0; i < params.size(); i++) a.add("p" + i);
                sb.append("super(").append(String.join(", ", a)).append("); ");
            }
            sb.append("}\n");
            return;
        }
        String what = src(owner) + "." + (ctor ? simple(owner) : m.name) + m.desc;
        sb.append(" { throw android.shim.Shim.todo(\"").append(what).append("\"); }\n");
    }

    private static String typeSig(String sig) { TypeSig t = new TypeSig(); new SignatureReader(sig).acceptType(t); return t.out(); }

    // ---- signature printers
    /** one Java type from a signature */
    static class TypeSig extends SignatureVisitor {
        final StringBuilder b = new StringBuilder();
        int dims = 0;
        final Deque<Boolean> argStarted = new ArrayDeque<>();
        TypeSig() { super(Opcodes.ASM9); }
        String out() { return b.toString(); }
        @Override public void visitBaseType(char d) { b.append(Type.getType(String.valueOf(d)).getClassName()); dimsOut(); }
        @Override public void visitTypeVariable(String name) { b.append(name); dimsOut(); }
        @Override public SignatureVisitor visitArrayType() { dims++; return this; }
        private int pendingDims = 0;
        private void dimsOut() { for (; dims > 0; dims--) b.append("[]"); }
        private final Deque<Integer> dimStack = new ArrayDeque<>();
        @Override public void visitClassType(String name) { dimStack.push(dims); dims = 0; b.append(src(name)); argStarted.push(false); }
        @Override public void visitInnerClassType(String name) { closeArgs(); argStarted.push(false); b.append('.').append(name); }
        @Override public void visitTypeArgument() { sep(); b.append('?'); }
        @Override public SignatureVisitor visitTypeArgument(char w) {
            sep();
            if (w == '+') b.append("? extends "); else if (w == '-') b.append("? super ");
            return this;
        }
        private void sep() { boolean st = argStarted.pop(); b.append(st ? ", " : "<"); argStarted.push(true); }
        private void closeArgs() { if (argStarted.pop()) b.append('>'); }
        @Override public void visitEnd() { closeArgs(); int d = dimStack.pop(); for (int i = 0; i < d; i++) b.append("[]"); }
    }

    static String typeParamsOf(List<String[]> tps) {
        if (tps.isEmpty()) return "";
        List<String> l = new ArrayList<>();
        for (String[] t : tps) l.add(t[1].isEmpty() ? t[0] : t[0] + " extends " + t[1]);
        return "<" + String.join(", ", l) + ">";
    }

    /** formal type parameters shared by class and method signatures */
    static class FormalSig extends SignatureVisitor {
        final List<String[]> tps = new ArrayList<>();
        final List<List<TypeSig>> bounds = new ArrayList<>();
        FormalSig() { super(Opcodes.ASM9); }
        @Override public void visitFormalTypeParameter(String name) { tps.add(new String[]{name, ""}); bounds.add(new ArrayList<>()); }
        @Override public SignatureVisitor visitClassBound() { TypeSig t = new TypeSig(); bounds.get(bounds.size() - 1).add(t); return t; }
        @Override public SignatureVisitor visitInterfaceBound() { return visitClassBound(); }
        String typeParams() {
            List<String[]> l = new ArrayList<>();
            for (int i = 0; i < tps.size(); i++) {
                List<String> bs = new ArrayList<>();
                for (TypeSig t : bounds.get(i)) if (!t.out().equals("java.lang.Object")) bs.add(t.out());
                l.add(new String[]{tps.get(i)[0], String.join(" & ", bs)});
            }
            return typeParamsOf(l);
        }
    }

    static class ClassSig extends FormalSig {
        String superType; final List<String> interfaces = new ArrayList<>();
        private TypeSig sup; private final List<TypeSig> itfs = new ArrayList<>();
        @Override public SignatureVisitor visitSuperclass() { sup = new TypeSig(); return sup; }
        @Override public SignatureVisitor visitInterface() { TypeSig t = new TypeSig(); itfs.add(t); return t; }
        @Override String typeParams() {
            superType = sup == null ? null : sup.out();
            interfaces.clear(); for (TypeSig t : itfs) interfaces.add(t.out());
            return super.typeParams();
        }
    }

    static class MethodSig extends FormalSig {
        final List<String> params = new ArrayList<>(); String ret;
        private final List<TypeSig> ps = new ArrayList<>(); private TypeSig r;
        @Override public SignatureVisitor visitParameterType() { TypeSig t = new TypeSig(); ps.add(t); return t; }
        @Override public SignatureVisitor visitReturnType() { r = new TypeSig(); return r; }
        @Override public SignatureVisitor visitExceptionType() { return new TypeSig(); }
        @Override String typeParams() {
            params.clear(); for (TypeSig t : ps) params.add(t.out());
            ret = r.out();
            return super.typeParams();
        }
    }
}
