package lj.eq;

import javax.swing.*;
import javax.swing.plaf.*;
import javax.swing.plaf.metal.DefaultMetalTheme;
import java.awt.*;

/** Unified application palette; Swing retains native-like move/resize semantics. */
final class StudioTheme extends DefaultMetalTheme {
    private static ColorUIResource ui(Color c) { return new ColorUIResource(c); }
    @Override public String getName(){return "LJ-EQ Studio";}
    @Override protected ColorUIResource getPrimary1(){return ui(Style.LINE);}
    @Override protected ColorUIResource getPrimary2(){return ui(Style.LIME);}
    @Override protected ColorUIResource getPrimary3(){return ui(Style.HEADER);}
    @Override protected ColorUIResource getSecondary1(){return ui(Style.LINE);}
    @Override protected ColorUIResource getSecondary2(){return ui(Style.DIM);}
    @Override protected ColorUIResource getSecondary3(){return ui(Style.PANEL);}
    @Override protected ColorUIResource getBlack(){return ui(Style.TXT);}
    @Override protected ColorUIResource getWhite(){return ui(Style.FIELD);}
    @Override public ColorUIResource getWindowTitleBackground(){return ui(Style.HEADER);}
    @Override public ColorUIResource getWindowTitleForeground(){return ui(Style.TXT);}
    @Override public ColorUIResource getWindowTitleInactiveBackground(){return ui(Style.BG);}
    @Override public ColorUIResource getWindowTitleInactiveForeground(){return ui(Style.MUTED);}
    @Override public FontUIResource getWindowTitleFont(){return new FontUIResource(Style.medium(13));}
    static void installDefaults(){
        for(String name:new String[]{"Panel","OptionPane","Label","Button","ToggleButton","CheckBox","RadioButton","TextField","TextArea","ComboBox","List","Table","Tree","Menu","MenuItem","RadioButtonMenuItem","CheckBoxMenuItem","PopupMenu","FileChooser","ScrollPane","Viewport","Slider","ToolTip","ProgressBar","TabbedPane"}){
            UIManager.put(name+".background",ui(Style.PANEL)); UIManager.put(name+".foreground",ui(Style.TXT)); UIManager.put(name+".font",new FontUIResource(Style.regular(13)));
        }
        for(String name:new String[]{"TextField","TextArea","PasswordField","FormattedTextField","List","Tree","Table","ComboBox"}){
            UIManager.put(name+".background",ui(Style.FIELD)); UIManager.put(name+".selectionBackground",ui(Style.c(0x315C61))); UIManager.put(name+".selectionForeground",ui(Style.TXT)); UIManager.put(name+".caretForeground",ui(Style.LIME));
        }
        for(String name:new String[]{"Menu","MenuItem","RadioButtonMenuItem","CheckBoxMenuItem"}){UIManager.put(name+".selectionBackground",ui(Style.c(0x29374A))); UIManager.put(name+".selectionForeground",ui(Style.TXT));}
        UIManager.put("OptionPane.messageForeground",ui(Style.TXT)); UIManager.put("OptionPane.messageFont",new FontUIResource(Style.regular(14))); UIManager.put("OptionPane.buttonFont",new FontUIResource(Style.medium(13)));
        UIManager.put("OptionPane.border",BorderFactory.createEmptyBorder(18,20,16,20)); UIManager.put("OptionPane.messageAreaBorder",BorderFactory.createEmptyBorder(8,8,12,8)); UIManager.put("OptionPane.buttonAreaBorder",BorderFactory.createEmptyBorder(8,0,0,0));
        UIManager.put("Button.select",ui(Style.c(0x29374A))); UIManager.put("Button.focus",ui(Style.LIME)); UIManager.put("Button.disabledText",ui(Style.DIM));
        UIManager.put("OptionPane.informationIcon",new NoticeIcon(0)); UIManager.put("OptionPane.questionIcon",new NoticeIcon(1)); UIManager.put("OptionPane.warningIcon",new NoticeIcon(2)); UIManager.put("OptionPane.errorIcon",new NoticeIcon(3));
        UIManager.put("InternalFrame.closeIcon",new WindowIcon(0)); UIManager.put("InternalFrame.iconifyIcon",new WindowIcon(1)); UIManager.put("InternalFrame.maximizeIcon",new WindowIcon(2)); UIManager.put("InternalFrame.minimizeIcon",new WindowIcon(3));
    }
    private record NoticeIcon(int type) implements Icon, UIResource {
        public int getIconWidth(){return 36;} public int getIconHeight(){return 36;}
        public void paintIcon(Component c,Graphics raw,int x,int y){
            Graphics2D g=Style.graphics(raw);g.translate(x,y);Color accent=type==3?Style.c(0xF38A9D):type==2?Style.c(0xF6CD77):Style.LIME;
            g.setColor(Style.alpha(accent,35));g.fillRoundRect(0,0,36,36,12,12);g.setColor(accent);g.setStroke(new BasicStroke(1.6f));g.drawRoundRect(1,1,33,33,12,12);
            Style.centered(g,type==0?"i":type==1?"?":"!",Style.medium(22),accent,18,18);g.dispose();
        }
    }
    private record WindowIcon(int type) implements Icon, UIResource {
        public int getIconWidth(){return 18;} public int getIconHeight(){return 18;}
        public void paintIcon(Component c,Graphics raw,int x,int y){
            Graphics2D g=Style.graphics(raw);g.translate(x,y);boolean hover=c instanceof AbstractButton b&&(b.getModel().isRollover()||b.getModel().isPressed());Color ink=type==0&&hover?Style.c(0xF38A9D):Style.TXT;
            if(hover){g.setColor(Style.alpha(ink,32));g.fillRoundRect(0,0,18,18,5,5);}
            if(type==0){Style.line(g,ink,1.5f,5,5,13,13);Style.line(g,ink,1.5f,13,5,5,13);}else if(type==1)Style.line(g,ink,1.5f,5,12,13,12);else{g.setColor(ink);g.setStroke(new BasicStroke(1.3f));if(type==2)g.drawRect(5,5,8,8);else{g.drawRect(7,4,7,7);g.setColor(Style.HEADER);g.fillRect(4,7,8,8);g.setColor(ink);g.drawRect(4,7,7,7);}}g.dispose();
        }
    }
}
