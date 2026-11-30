#include "sfx/application/newsletter_editor.hpp"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <deque>
namespace app=sfx::application;
namespace {unsigned checks{};void check(bool value,const char* message){++checks;if(!value)throw std::runtime_error(message);}}
#include "newsletter_session_checks.inc"
int main(int argc,char** argv){try{
    check(argc==2,"source fixture argument");std::ifstream file(argv[1],std::ios::binary);const std::string original((std::istreambuf_iterator<char>(file)),{});
    check(original.size()==6698,"exact synthetic source fixture length");app::NewsletterDocument doc;check(doc.load(original)&&doc.bytes()==original,"whole document no-change bytes exact");
    app::MessageEditorScreen screen;check(doc.update_frame(80,25,screen).find("\x1b[2J")!=std::string::npos,"initial frame clears once");
    doc.apply({app::MessageEditorKey::right});const auto cursor_update=doc.update_frame(80,25,screen);
    check(cursor_update.find("\x1b[2J")==std::string::npos&&cursor_update.size()<100,"cursor movement uses bounded update without full-screen flash");
    check(doc.update_frame(80,25,screen).empty(),"unchanged frame writes nothing");
    for(unsigned n=0;n<17;++n)doc.apply({app::MessageEditorKey::down});
    check(doc.frame(80,25).find("SFXEditor")!=std::string::npos&&doc.bytes()==original,"render and movement never normalize bytes");
    check(doc.replace_line(1,"Edited header"),"bounded line edit accepted");const auto line_end=original.find('\r');
    check(doc.bytes()=="Edited header"+original.substr(line_end),"bounded edit preserves every unaffected byte including trailing spaces and final state");
    check(doc.load("A\tB\r\nC\nD\rE  "),"mixed separators accepted");doc.apply({app::MessageEditorKey::end});doc.apply({app::MessageEditorKey::text,'!'});
    check(doc.bytes()=="A\tB!\r\nC\nD\rE  ","edit retains tab and all mixed separators");
    doc.apply({app::MessageEditorKey::right});doc.apply({app::MessageEditorKey::backspace});check(doc.bytes()=="A\tB!C\nD\rE  ","backspace removes CRLF as one line break");
    check(doc.load("a\r\nb")&&doc.insert_line(2,"new\tline"),"insert existing-line position");check(doc.bytes()=="a\r\nnew\tline\r\nb","insert leaves original final newline absent");
    check(doc.delete_line(2)&&doc.bytes()=="a\r\nb","delete restores exact original bytes");
    check(doc.load("")&&doc.apply({app::MessageEditorKey::text,0xdb})&&doc.bytes()==std::string("\xdb",1),"new file supports CP437 extended glyph");
    const auto kept=doc.bytes();check(!doc.load("\x1b[31mANSI")&&doc.bytes()==kept,"ANSI content refused without draft mutation");
    check(!doc.load(std::string(app::NewsletterDocument::maximum_bytes+1,'x'))&&doc.bytes()==kept,"oversized content refused unchanged");
    check(doc.load("\tX\r\n  Y"),"tab movement fixture");doc.apply({app::MessageEditorKey::right});doc.apply({app::MessageEditorKey::text,'!'});check(doc.bytes()=="\t!X\r\n  Y","cursor offset preserves literal tab");
    check(doc.load("last  ")&&doc.apply({app::MessageEditorKey::end})&&doc.apply({app::MessageEditorKey::enter})&&doc.bytes()=="last  \r\n","explicit Enter alone adds new final newline");
    const auto type=[&](const std::string_view text){
        for (const unsigned char byte:text) check(doc.apply({app::MessageEditorKey::text,byte}),"typed newsletter character");
    };
    check(doc.load(""),"new newsletter for right-edge typing");
    doc.update_frame(80,25,screen);
    const std::string first_word(76,'a');
    type(first_word+" BC");
    doc.update_frame(80,25,screen);
    check(screen.rows[2]==first_word+" BC" && screen.cursor_column==80,"79th character retains the left edge");
    type("D");
    doc.update_frame(80,25,screen);
    check(doc.bytes()==first_word+"\r\nBCD" && screen.cursor_row==4 && screen.cursor_column==4,"typing moves the current word to the next line");
    check(doc.load(first_word+"  \r\n\tASCII art  \nEnd"),"existing newsletter with mixed formatting");
    doc.update_frame(80,25,screen);
    doc.apply({app::MessageEditorKey::end});
    type("BC");
    check(doc.bytes()==first_word+"  \r\nBC\r\n\tASCII art  \nEnd","wrap preserves existing trailing spaces and ASCII art bytes");
    const std::string long_line(100,'z');
    check(doc.load(long_line+"\n"),"previously saved wide row");
    doc.apply({app::MessageEditorKey::end});
    doc.update_frame(80,25,screen);
    type("A");
    check(doc.bytes()==long_line+"\nA\n","appending preserves the existing wide row and LF format");
    check(doc.load(""),"new narrow newsletter");
    doc.update_frame(40,20,screen);
    const std::string token(39,'x');
    type(token+"y");
    check(doc.bytes()==token+"\r\ny","a long unspaced word wraps at the selected terminal width");
    const std::string limit(app::NewsletterDocument::maximum_bytes-1,'m');
    check(doc.load(limit),"newsletter near storage limit");
    doc.apply({app::MessageEditorKey::end});
    doc.update_frame(80,25,screen);
    check(!doc.apply({app::MessageEditorKey::text,'X'}) && doc.bytes()==limit,"wrap exceeding the storage limit leaves the draft unchanged");
    session_checks(original);
    std::cout<<"PASS newsletter document and session "<<checks<<" checks\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL newsletter document: "<<e.what()<<'\n';return 1;}}
