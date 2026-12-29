package org.dc4engine;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.nio.charset.Charset;
import java.nio.file.Files;
import java.util.Arrays;

/** app_process fixture host for the production JNI exports; no Android UI. */
public final class Arisa32Activity {
    private native void dc4Configure(String saves, String overlay, String encoding, String font, String language);
    private native boolean dc4Init(String data);
    private native void dc4Quit();
    private native String dc4Touch(int action, int x, int y);
    private native String dc4CurrentLine();
    private native String dc4Status();
    private native boolean dc4Advance();
    private native boolean dc4SaveLoadAllowed();
    private native String dc4Save(String path);
    private native String dc4Load(String path);
    private native String dc4SlotsOpen(boolean loading, boolean latest, boolean quick);
    private native String dc4SetPaused(boolean paused, String checkpoint);
    private native boolean dc4SetSidebarVisible(boolean visible);
    private native void dc4CloseSidebarImmediately();
    private native boolean dc4SidebarVisible();
    private native String dc4BackOrSidemenu(boolean slots, boolean backlog);
    private native String dc4RequestConfirm(String action);
    private native boolean dc4ConfirmActive();

    public String decodeSjis(byte[] bytes) {
        return new String(bytes, Charset.forName("windows-31j"));
    }

    private static void check(boolean value, String message) {
        if (!value) throw new AssertionError(message);
    }

    private static void write(File path, byte[] bytes) throws Exception {
        path.getParentFile().mkdirs();
        try (FileOutputStream out = new FileOutputStream(path)) { out.write(bytes); }
    }

    private static void word(ByteArrayOutputStream out, int value) {
        out.write(value & 255); out.write(value >> 8 & 255);
    }

    private static ByteArrayOutputStream script(int version) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(new byte[]{1,0,0,0,3,0,0,0,0,0,(byte)version,(byte)(version >> 8),0});
        return out;
    }

    private static void text(ByteArrayOutputStream out, String value, int version) {
        out.write(version == 0x9d72 ? 0x4f : 0x6b);
        for (int i=0; i<value.length(); ++i) out.write(value.charAt(i)-0x20);
        out.write(0);
    }

    private static void dmButton(ByteArrayOutputStream out, int x, int y, int width, String action) throws Exception {
        out.write(0x54); word(out,x); word(out,y); word(out,x+width); word(out,y+20);
        out.write(0x3d); out.write(action.getBytes("US-ASCII")); out.write(0);
    }

    private static void sidebarImage(File path) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(new byte[]{'C','R','X','G',0,0,0,0});
        word(out,64); word(out,64); word(out,1); word(out,0); word(out,0); word(out,0);
        byte[] literals = {(byte)255,80,80,80,80,80,80,80,80};
        for (int i=0;i<64*64*3;i+=8) out.write(literals);
        write(path,out.toByteArray());
    }

    private static void fixture(File root, int version, boolean known, int replay) throws Exception {
        boolean dm = version == 0x9d72;
        ByteArrayOutputStream main = script(version);
        main.write(dm ? 0x62 : 0x82); word(main,9); word(main,7); word(main,replay); word(main,0);
        text(main,"FIRST",version); text(main,"SECOND",version); main.write(0);
        write(new File(root,"MES/main.mes"),main.toByteArray());
        if (known && !dm) write(new File(root,"MES/DC4_KYO20190204A1.MES"),main.toByteArray());
        ByteArrayOutputStream ui = script(version);
        int[] edges = {708,822,937,1010,1082};
        String[] actions = {":qs",":ql",":ds",":dl"};
        for (int i=0;i<actions.length;++i) {
            if (dm) dmButton(ui,560+80*i,420,80,actions[i]);
            else {
                ui.write(0x72); word(ui,edges[i]); word(ui,695); word(ui,edges[i+1]); word(ui,720);
                ui.write(0x54); ui.write(actions[i].getBytes("US-ASCII")); ui.write(0);
            }
        }
        if (dm) {
            dmButton(ui,900,420,40,":option");
            ui.write(new byte[]{0x17,1,0});
            ByteArrayOutputStream sidebar = script(version);
            dmButton(sidebar,872,72,40,"save");
            dmButton(sidebar,872,112,40,"load");
            sidebar.write(0);
            write(new File(root,"MES/advmenu.mes"),sidebar.toByteArray());
            sidebarImage(new File(root,"GRP/SYSTEM/ADVMENU_CHIP.CRX"));
        }
        ui.write(0);
        write(new File(root,dm ? "MES/start.mes" : "MES/win_size.mes"),ui.toByteArray());
    }

    private void verify(File root, int version, boolean known, int replay) throws Exception {
        fixture(root,version,known,replay);
        File saves = new File(root,"saves"); saves.mkdirs();
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
        check(dc4Init(root.getAbsolutePath()),"initialization: "+root);
        try {
            boolean dm = version == 0x9d72;
            boolean disabled = (known || dm) && replay != 0;
            check(dc4SaveLoadAllowed() != disabled,"replay policy: "+root);
            String line = dc4CurrentLine();
            check("FIRST".equals(line),"fixture dialogue: "+line);
            String serial = dc4Status().split(";")[0];
            int[] xs = dm ? new int[]{750,850,950,1050} : new int[]{760,880,972,1046};
            int y = dm ? 535 : 705;
            String[] actions = {":qs",":ql",":ds",":dl"};
            for (int i=0;i<xs.length;++i) {
                check(dc4Touch(0,xs[i],y).isEmpty(),"touch down "+actions[i]);
                String result = dc4Touch(1,xs[i],y);
                check(result.equals(disabled ? "" : actions[i]),"touch "+actions[i]+" returned: "+result);
                check(line.equals(dc4CurrentLine()) && serial.equals(dc4Status().split(";")[0]),
                        "toolbar tap advanced dialogue: "+actions[i]);
            }
            if (dm) {
                check(dc4Touch(0,1150,535).isEmpty(),"sidebar button down");
                // Settings remain accessible during replay. The save sidebar is gated separately.
                check(dc4Touch(1,1150,535).equals(":option"),"settings button policy");
                check(dc4SetSidebarVisible(true) != disabled,"direct sidebar policy");
                check(dc4SidebarVisible() != disabled,"sidebar visibility policy");
                dc4SetSidebarVisible(false);
                check(dc4BackOrSidemenu(false,false).isEmpty(),"Back/sidebar dispatch");
                check(dc4SidebarVisible() != disabled,"Back/sidebar policy");
                dc4SetSidebarVisible(false);
                check(line.equals(dc4CurrentLine()) && serial.equals(dc4Status().split(";")[0]),
                        "sidebar attempt advanced dialogue");
            }
            File saved = new File(saves,"story.dc4sav");
            byte[] sentinel = {107,101,101,112};
            if (disabled) {
                write(saved,sentinel);
                check(dc4Save(saved.getAbsolutePath()).contains("unavailable during scene replay"),"save guard");
                check(dc4Load(saved.getAbsolutePath()).contains("unavailable during scene replay"),"load guard");
                check(Arrays.equals(Files.readAllBytes(saved.toPath()),sentinel),"save bytes changed");
                check(dc4SlotsOpen(false,false,false).contains("unavailable during scene replay"),"save screen guard");
                check(dc4SlotsOpen(true,false,false).contains("unavailable during scene replay"),"load screen guard");
                check(dc4SlotsOpen(true,true,true).contains("unavailable during scene replay"),"quick/latest screen guard");
                for (String action : new String[]{"quick-save","quick-load"}) {
                    check(dc4RequestConfirm(action).isEmpty(),action+" confirmation guard");
                    check(!dc4ConfirmActive(),action+" opened a confirmation");
                }
                File checkpoint = new File(saves,"pause.dc4save"); write(checkpoint,sentinel);
                dc4SetPaused(true,checkpoint.getAbsolutePath());
                check(Arrays.equals(Files.readAllBytes(checkpoint.toPath()),sentinel),"pause checkpoint changed");
                dc4SetPaused(false,"");
                check(line.equals(dc4CurrentLine()) && serial.equals(dc4Status().split(";")[0]),"rejected persistence changed dialogue");
            } else {
                check(dc4Save(saved.getAbsolutePath()).isEmpty(),"ordinary save failed");
                check(dc4Load(saved.getAbsolutePath()).isEmpty(),"ordinary load failed");
                check(line.equals(dc4CurrentLine()),"ordinary load changed saved dialogue");
            }
            System.out.println("PASS version="+Integer.toHexString(version)+" known="+known+" replay="+replay
                    +" toolbar="+(disabled?"silent, consumed":"normal actions")+" storage="+(disabled?"blocked, bytes retained":"round trip"));
        } finally { dc4Quit(); }
    }

    private void verifyTranslationSpaces(File root) throws Exception {
        String expected = "Apparently, even people keep spaces between words.";
        ByteArrayOutputStream main = script(0xabb6);
        text(main,expected.replace(' ','\u007f'),0xabb6);
        main.write(0);
        write(new File(root,"MES/main.mes"),main.toByteArray());
        File saves = new File(root,"saves"); saves.mkdirs();
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
        check(dc4Init(root.getAbsolutePath()),"translation fixture initialization");
        try {
            check(expected.equals(dc4CurrentLine()),"Android CP932 translation spaces: "+dc4CurrentLine());
            System.out.println("PASS Android CP932 translation spaces through Java decoder");
        } finally { dc4Quit(); }
    }

    private static void string(ByteArrayOutputStream out, int op, String value) throws Exception {
        out.write(op); out.write(value.getBytes("US-ASCII")); out.write(0);
    }

    private static void words(ByteArrayOutputStream out, int op, int a, int b, int c, int d) {
        out.write(op); word(out,a); word(out,b); word(out,c); word(out,d);
    }

    private void verifyEmptyChoiceSlot(File root, int version) throws Exception {
        ByteArrayOutputStream main = script(version);
        main.write(new byte[]{4,0,0,9,1,0});
        for (String label : new String[]{"left","right"}) {
            string(main,0x5c,label);
            main.write(0x6c);
            for (char c : label.toCharArray()) main.write(c-0x20);
            main.write(0);
        }
        main.write(new byte[]{10,0,0});
        for (String label : new String[]{"left","right"}) {
            string(main,0x4b,label);
            text(main,label,version);
            main.write(0);
        }
        write(new File(root,"MES/main.mes"),main.toByteArray());
        write(new File(root,"MES/DC4_KYO20190204A1.MES"),main.toByteArray());
        File saves = new File(root,"saves"); saves.mkdirs();
        File slot = new File(saves,version==0xaab6 ? "DC403.dat" : "DC4PHDL03.dat");
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
        check(dc4Init(root.getAbsolutePath()),"choice fixture initialization");
        try {
            check(dc4CurrentLine().isEmpty() && dc4Status().split(";")[1].equals("1"),"empty dialogue choice");
            String error = dc4Save(slot.getAbsolutePath());
            check(error.isEmpty(),"native choice save failed " + error);
            check(slot.length()==0x56fe4 && new File(slot+".arisa").isFile(),"slot pair missing");
            dc4Quit();
            dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
            check(dc4Init(root.getAbsolutePath()),"restart before choice load");
            check(dc4Load(slot.getAbsolutePath()).isEmpty(),"native choice load");
            check(dc4CurrentLine().isEmpty() && dc4Status().split(";")[1].equals("1"),"choice lost after restart");
            int area = dc4Status().split(";")[5].equals("1") ? 480 : 720;
            check(dc4Touch(0,640,area/2+34).isEmpty(),"choice touch down");
            check(dc4Touch(1,640,area/2+34).isEmpty(),"choice touch up");
            check("right".equals(dc4CurrentLine()),"wrong branch after slot load");
            System.out.println("PASS empty dialogue native choice slot " + slot.getName());
        } finally { dc4Quit(); }
    }

    private static byte[] classicScript(boolean dcpc, ByteArrayOutputStream code, int... labels) throws Exception {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        word(out,labels.length); word(out,0);
        for (int offset : labels) { word(out,offset+2); word(out,0); }
        word(out,dcpc ? 0x2163 : 0x9969);
        code.writeTo(out);
        return out.toByteArray();
    }

    private static void classicLine(ByteArrayOutputStream code, boolean dcpc, String value) {
        code.write(0x4c);
        for (char ch : value.toCharArray()) code.write(dcpc ? ch ^ 255 : ch - 0x20);
        code.write(0); code.write(0);
    }

    private static void mapFixture(File root, boolean dcpc) throws Exception {
        String map = dcpc ? "map0225b" : "kimo_kko";
        int jump = dcpc ? 0x3b : 0x3a;
        ByteArrayOutputStream start = new ByteArrayOutputStream();
        if (dcpc) {
            string(start,0x32,"04");
            string(start,0x36,map);
        } else {
            start.write(0x2e);
            string(start,0,map);
        }
        start.write(0);
        byte[] entry = classicScript(dcpc,start,0);
        write(new File(root,"MES/main.mes"),entry);
        write(new File(root,"MES/start.mes"),entry);
        if (!dcpc) {
            write(new File(root,"MES/win_size.mes"),entry);
            write(new File(root,"MES/ed_ais.mes"),entry);
            write(new File(root,"MES/ed_erk.mes"),entry);
        }
        ByteArrayOutputStream code = new ByteArrayOutputStream();
        string(code,dcpc ? 0x32 : 0x35,"menu0");
        code.write(new byte[]{4,0,0});
        int checkpoint = code.size();
        if (dcpc) {
            code.write(new byte[]{0x1b,1,0});
            string(code,jump,"menu0");
            code.write(new byte[]{4,1,0});
        }
        int layout = code.size();
        code.write(new byte[]{0x17,0,0});
        words(code,0x4f,40,88,192,120);
        string(code,jump,"pos0");
        string(code,jump+1,"opt");
        code.write(new byte[]{10,0,0});
        string(code,dcpc ? 0x32 : 0x35,"pos0");
        classicLine(code,dcpc,"ARRIVED");
        write(new File(root,"MES/"+map+".mes"),dcpc ? classicScript(true,code,checkpoint,layout)
                : classicScript(false,code,layout));
        ByteArrayOutputStream sidebar = new ByteArrayOutputStream();
        words(sidebar,0x4f,528,325,752,365);
        string(sidebar,jump,"save");
        sidebar.write(new byte[]{10,0,0,0});
        write(new File(root,"MES/advmenu.mes"),classicScript(dcpc,sidebar,0));
        sidebarImage(new File(root,dcpc ? "GRP/system/advchip.crx" : "GRP/system/quickoption_chip00.crx"));
    }

    private void verifyClassicMap(File root, boolean dcpc) throws Exception {
        mapFixture(root,dcpc);
        File saves = new File(root,"saves"); saves.mkdirs();
        File slot = new File(saves,dcpc ? "dcpc02.dat" : "DC2PC02.dat");
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","jp");
        check(dc4Init(root.getAbsolutePath()),"classic map initialization "+root);
        try {
            check(dc4CurrentLine().isEmpty(),"map advanced on entry");
            dc4BackOrSidemenu(false,false);
            check(dc4SidebarVisible(),"Back did not open the map sidebar "+root+" "+dc4Status());
            check(dc4Touch(0,900,415).isEmpty(),"map sidebar touch down");
            check(":ds".equals(dc4Touch(1,900,415)),"map save button "+slot);
            dc4CloseSidebarImmediately();
            String error = dc4Save(slot.getAbsolutePath());
            check(error.isEmpty() && slot.isFile(),"map save "+slot+" "+error);
            dc4Quit();
            ByteArrayOutputStream boot = new ByteArrayOutputStream();
            if (dcpc) string(boot,0x32,"04");
            classicLine(boot,dcpc,"RESTART");
            write(new File(root,dcpc ? "MES/start.mes" : "MES/main.mes"),classicScript(dcpc,boot,0));
            dc4Configure(saves.getAbsolutePath(),"","windows-31j","","jp");
            check(dc4Init(root.getAbsolutePath()) && "RESTART".equals(dc4CurrentLine()),"classic map restart "+slot);
            error = dc4Load(slot.getAbsolutePath());
            check(error.isEmpty() && dc4CurrentLine().isEmpty(),"map load "+error+" "+dc4CurrentLine());
            check(dc4Touch(0,250,120).isEmpty(),"map touch down");
            check(dc4Touch(1,250,120).isEmpty(),"map touch up");
            check("ARRIVED".equals(dc4CurrentLine()),"map destination after load "+slot+" "+dc4CurrentLine());
            System.out.println("PASS classic map Back, Save, restart, load and touch "+slot.getName());
        } finally { dc4Quit(); }
    }

    private void verifyMapRoute(File root, int version, int[] picks, int expected, boolean saved) throws Exception {
        ByteArrayOutputStream main = script(version);
        for (int i=0;i<4;++i) words(main,0x82,5,i,0,0);
        for (int map=0;map<4;++map) {
            text(main,"MAP"+map,version);
            main.write(new byte[]{9,1,0});
            for (int i=0;i<4;++i) {
                string(main,0x5c,"map"+map+"pick"+i);
                main.write(0x6c);
                for (char c : ("Option"+i).toCharArray()) main.write(c-0x20);
                main.write(0);
            }
            main.write(new byte[]{10,0,0});
            for (int i=0;i<4;++i) {
                string(main,0x4b,"map"+map+"pick"+i);
                words(main,0x82,5,i,1,1);
                string(main,0x54,"map"+map+"end");
            }
            string(main,0x4b,"map"+map+"end");
        }
        text(main,"BEFORE_ROUTE",version);
        main.write(new byte[]{0x1e,2,0});
        for (int i=0;i<4;++i) {
            words(main,0x86,3,0,i,0);
            main.write(new byte[]{2,1,0});
            string(main,0x4f,"route"+i);
            main.write(new byte[]{0x20,1,1});
            ByteArrayOutputStream route = script(version);
            text(route,"ROUTE"+i,version); route.write(0);
            write(new File(root,"MES/route"+i+".mes"),route.toByteArray());
        }
        main.write(0);
        write(new File(root,"MES/main.mes"),main.toByteArray());
        write(new File(root,"MES/DC4_KYO20190204A1.MES"),main.toByteArray());
        File saves = new File(root,"saves"); saves.mkdirs();
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
        check(dc4Init(root.getAbsolutePath()),"map fixture initialization");
        try {
            for (int map=0;map<4;++map) {
                check(("MAP"+map).equals(dc4CurrentLine()),"map dialogue "+dc4CurrentLine());
                for (int step=0;step<4 && !dc4Status().split(";")[1].equals("1");++step) dc4Advance();
                check(dc4Status().split(";")[1].equals("1"),"map did not show choices");
                if (saved) {
                    File slot = new File(saves,"map.dc4sav");
                    check(dc4Save(slot.getAbsolutePath()).isEmpty(),"save at map "+map);
                    // Restart the native host so no live route variables can survive the load.
                    dc4Quit();
                    dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
                    check(dc4Init(root.getAbsolutePath()),"restart before map load");
                    check(dc4Load(slot.getAbsolutePath()).isEmpty(),"load at map "+map);
                    check(dc4Status().split(";")[1].equals("1"),"load lost map choices");
                }
                int area = dc4Status().split(";")[5].equals("1") ? 480 : 720;
                int y = (area-4*74)/2 + picks[map]*74 + 34;
                check(dc4Touch(0,640,y).isEmpty(),"map touch down");
                check(dc4Touch(1,640,y).isEmpty(),"map touch up");
            }
            check("BEFORE_ROUTE".equals(dc4CurrentLine()),"four map choices did not finish");
            for (int step=0;step<4 && !dc4CurrentLine().startsWith("ROUTE");++step) dc4Advance();
            check(("ROUTE"+expected).equals(dc4CurrentLine()),"wrong route: "+dc4CurrentLine());
            System.out.println("PASS map route version="+Integer.toHexString(version)+" picks="+Arrays.toString(picks)
                    +" route="+expected+" save/restart="+saved);
        } finally { dc4Quit(); }
    }

    private void verifyLockedProgress(File root, int version, boolean saved) throws Exception {
        ByteArrayOutputStream main = script(version);
        text(main,"BEFORE_GATE",version);
        for (int flag : new int[]{100,107,112}) {
            words(main,0x86,100,flag,0,1);
            main.write(new byte[]{2,1,0});
            text(main,"INCORRECTLY_UNLOCKED",version);
            main.write(new byte[]{0x20,1,1});
        }
        text(main,"LOCKED",version);main.write(0);
        write(new File(root,"MES/main.mes"),main.toByteArray());
        write(new File(root,"MES/DC4_KYO20190204A1.MES"),main.toByteArray());
        File saves = new File(root,"saves");saves.mkdirs();
        dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
        check(dc4Init(root.getAbsolutePath()),"progress fixture initialization");
        try {
            check("BEFORE_GATE".equals(dc4CurrentLine()),"before progression gate");
            if(saved) {
                File slot = new File(saves,"progress.dc4sav");
                check(dc4Save(slot.getAbsolutePath()).isEmpty(),"save before progression gate");
                dc4Quit();
                dc4Configure(saves.getAbsolutePath(),"","windows-31j","","en");
                check(dc4Init(root.getAbsolutePath()),"progress restart");
                check(dc4Load(slot.getAbsolutePath()).isEmpty(),"load before progression gate");
            }
            for(int step=0;step<4 && "BEFORE_GATE".equals(dc4CurrentLine());++step)dc4Advance();
            check("LOCKED".equals(dc4CurrentLine()),"fresh/restored progress unlocked: "+dc4CurrentLine());
            System.out.println("PASS locked progression version="+Integer.toHexString(version)+" save/restart="+saved);
        } finally { dc4Quit(); }
    }

    public static void main(String[] args) {
        try { run(args); }
        catch (Throwable error) {
            // app_process normally routes uncaught exceptions to logcat and
            // kills the process; keep assertion evidence in the captured log.
            error.printStackTrace(System.err);
            System.exit(1);
        }
    }

    private static void run(String[] args) throws Exception {
        if (args.length != 1) throw new IllegalArgumentException("isolated library/fixture directory");
        File root = new File(args[0]);
        System.load(new File(root,"libarisa32.so").getAbsolutePath());
        Arisa32Activity host = new Arisa32Activity();
        host.verifyClassicMap(new File(root,"org.dc4engine/dcpc-map"),true);
        host.verifyClassicMap(new File(root,"org.dc4engine/dc2pc-map"),false);
        for (int version : new int[]{0xaab6,0xabb6}) {
            host.verify(new File(root,"org.dc4engine/"+version+"-replay"),version,true,1);
            host.verify(new File(root,"org.dc4engine/"+version+"-story"),version,true,0);
            host.verify(new File(root,"org.dc4engine/"+version+"-other"),version,false,1);
        }
        for (int replay : new int[]{1,2,0})
            host.verify(new File(root,"org.dc4engine/dc2dm-"+replay),0x9d72,false,replay);
        System.out.println("All 9 Android JNI replay cases passed.");
        host.verifyTranslationSpaces(new File(root,"org.dc4engine/cp932-spaces"));
        for (int version : new int[]{0xaab6,0xabb6})
            host.verifyEmptyChoiceSlot(new File(root,"org.dc4engine/choice-"+version),version);
        int[][] paths = {{0,0,0,0},{1,1,1,1},{2,2,2,2},{3,3,3,3},{3,2,2,3},{1,0,1,0}};
        int[] routes = {0,1,2,3,2,0};
        for (int version : new int[]{0xaab6,0xabb6})
        for (boolean saved : new boolean[]{false,true})
        for (int i=0;i<paths.length;++i)
            host.verifyMapRoute(new File(root,"org.dc4engine/map-"+version+"-"+saved+"-"+i),
                    version,paths[i],routes[i],saved);
        System.out.println("All 24 Android JNI map route cases passed.");
        for(int version:new int[]{0xaab6,0xabb6})for(boolean saved:new boolean[]{false,true})
            host.verifyLockedProgress(new File(root,"org.dc4engine/progress-"+version+"-"+saved),version,saved);
        System.out.println("All 4 Android JNI locked progression cases passed.");
    }
}
