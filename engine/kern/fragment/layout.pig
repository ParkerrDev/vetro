# std140 base alignment and size in 32-bit words, flat scalar/vector blocks.
task {
    buf widths[1024];
    proc main() {
        var at=0;
        var n=read(0,widths,0,len(widths));
        while n>0 {
            var i=0;
            while i<n {
                let width=widths[i];
                if width<1 || width>4 { fail("bad vector width"); }
                var align=width;
                if width==3 { align=4; }
                let start=(at+align-1)/align*align;
                number(1,start);
                byte(1,10);
                at=start+width;
                i=i+1;
            }
            n=read(0,widths,0,len(widths));
        }
        return 0;
    }
}
