package lj.eq;
import javax.swing.*;
import java.awt.event.*;
public final class NavigationTest {
    public static void main(String[] args)throws Exception {
        SwingUtilities.invokeAndWait(()->{
            Main.theme();Editor e=new Editor(new Equalizer(8));
            for(boolean mac:new boolean[]{false,true}){
                StudioNavigation nav=new StudioNavigation(e,mac);JMenuBar menu=nav.menuBar();
                if(menu.getMenuCount()!=4||nav.toolbar().getComponentCount()!=2)throw new AssertionError("navigation layout");
                KeyStroke open=menu.getMenu(0).getItem(0).getAccelerator();
                if(open.getKeyCode()!=KeyEvent.VK_O||(open.getModifiers()&(mac?InputEvent.META_DOWN_MASK:InputEvent.CTRL_DOWN_MASK))==0)throw new AssertionError("shortcut");
                menu.getMenu(1).getItem(4).doClick();
            }
            e.transport.player.close();
        });
        System.out.println("OK: desktop commands, toolbar, platform shortcuts and stop command");
    }
}
