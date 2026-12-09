// bpcheck: parses Android.bp files with Blueprint's own parser (build/blueprint/parser at the tag LineageOS 24.0
// uses, android-17.0.0_r1) and prints one JSON object per line:
//
//	{"kind":"error","file":..,"line":..,"msg":..}            a parse or evaluation error (Soong would stop here)
//	{"kind":"format","file":..,"diff":..}                    the file is not what bpfmt would print
//	{"kind":"module","file":..,"line":..,"type":..,"props":{..}}  every module, with its properties evaluated
//
// The semantic checks (module types Soong knows, files that exist, names that resolve) are done by bp_check.py on
// this output. run.sh builds this program with the parser package copied from the cache (no network, no go.sum):
// the import path "glvalidate/parser" is rewritten there.
package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"os"
	"strings"

	"glvalidate/parser"
)

type out map[string]interface{}

func emit(o out) {
	b, _ := json.Marshal(o)
	fmt.Println(string(b))
}

func value(e parser.Expression) interface{} {
	switch v := e.(type) {
	case *parser.String:
		return v.Value
	case *parser.Bool:
		return v.Value
	case *parser.Int64:
		return v.Value
	case *parser.List:
		l := []interface{}{}
		for _, x := range v.Values {
			l = append(l, value(x))
		}
		return l
	case *parser.Map:
		m := map[string]interface{}{}
		for _, p := range v.Properties {
			m[p.Name] = value(p.Value)
		}
		return m
	case *parser.Select:
		return map[string]interface{}{"__select__": true}
	default:
		return fmt.Sprintf("__unevaluated__ %T", e)
	}
}

func main() {
	rc := 0
	for _, path := range os.Args[1:] {
		src, err := os.ReadFile(path)
		if err != nil {
			emit(out{"kind": "error", "file": path, "line": 0, "msg": err.Error()})
			rc = 1
			continue
		}
		// formatting, as bpfmt (without -s) does it
		if f, errs := parser.Parse(path, bytes.NewReader(src)); len(errs) == 0 {
			if res, err := parser.Print(f); err == nil && !bytes.Equal(res, src) {
				emit(out{"kind": "format", "file": path, "diff": firstDiff(string(src), string(res))})
			}
		}
		f, errs := parser.ParseAndEval(path, bytes.NewReader(src), parser.NewScope(nil))
		if len(errs) > 0 {
			for _, e := range errs {
				line := 0
				if pe, ok := e.(*parser.ParseError); ok {
					line = pe.Pos.Line
				}
				emit(out{"kind": "error", "file": path, "line": line, "msg": e.Error()})
			}
			rc = 1
			continue
		}
		for _, d := range f.Defs {
			m, ok := d.(*parser.Module)
			if !ok {
				continue
			}
			props := map[string]interface{}{}
			dups := []string{}
			for _, p := range m.Properties {
				if _, seen := props[p.Name]; seen {
					dups = append(dups, p.Name)
				}
				props[p.Name] = value(p.Value)
			}
			o := out{"kind": "module", "file": path, "line": m.TypePos.Line, "type": m.Type, "props": props}
			if len(dups) > 0 {
				o["duplicate_props"] = dups
			}
			emit(o)
		}
	}
	os.Exit(rc)
}

// firstDiff: the first differing line, as "line N: have <x> / bpfmt <y>".
func firstDiff(a, b string) string {
	al, bl := strings.Split(a, "\n"), strings.Split(b, "\n")
	for i := 0; i < len(al) || i < len(bl); i++ {
		var x, y string
		if i < len(al) {
			x = al[i]
		}
		if i < len(bl) {
			y = bl[i]
		}
		if x != y {
			return fmt.Sprintf("line %d: have %q, bpfmt prints %q", i+1, x, y)
		}
	}
	return ""
}
