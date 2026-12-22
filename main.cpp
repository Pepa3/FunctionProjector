#define _USE_MATH_DEFINES
#include <SFML/Graphics.hpp>
#include <filesystem>
#include <iostream>
#include <optional>
#include <fstream>
#include <sstream>
#include <chrono>
#include <math.h>
#include <Lepton.h>
#include <map>
/*
* TODO: show mouse intersections with curves
* TODO: fix crash when zooming out too much => std::bad_alloc happens
* TODO: screenshot cli argument
* TODO: is there a better place to show mouse coordinates?
* TODO: better --single function order
*/
using clk = std::chrono::high_resolution_clock;
namespace fs = std::filesystem;
void printHelp();
void redraw();

std::vector<Lepton::CompiledExpression> f;
std::vector<Lepton::CompiledExpression> f2;
std::map<std::string, double> constants = std::map<std::string, double>();
std::vector<sf::VertexArray> curve;
sf::VertexArray pts(sf::Lines);
sf::VertexArray mouseAxis(sf::Lines, 4);
sf::VertexArray axis(sf::Lines, 4);
const sf::Color curveColors[3] = {sf::Color::Green, sf::Color::Blue, sf::Color::Yellow};
sf::Text text;
sf::Text mousePos;

int wwidth = 1000, wheight = 600;
int resolution = 1500;//number of curve vertex points
//larger values mean more zoomed out view
float zoomY = 3.f;
float zoomX = 6.f;
float mx = 500, my = 300;

std::string inputFile = "function.txt";
std::string outputFile = "screen.png";
std::string fontFile = "font.ttf";

int                 benchFrames = 3;

bool                showAxis = true;
bool                showText = true;
bool                watch = false;
fs::file_time_type  watchLastTime;
bool                watchInit = false;
std::optional<int> singleFunc;
std::vector<std::string> expressionArgs;

float   offsetX = 0.f, offsetY = 0.f;
bool    panning = false;
int     panStartX = 0, panStartY = 0;
float   panStartOffsetX = 0.f, panStartOffsetY = 0.f;
float   dragDX = 0.f, dragDY = 0.f;

std::string rewriteLog10(std::string src){
    while(true){
        size_t pos = src.find("log10(");
        if(pos == std::string::npos) break;
        size_t start = pos + 6;
        int depth = 1;
        size_t end = start;
        while(end < src.size() && depth > 0){
            if(src[end] == '(') depth++;
            else if(src[end] == ')') depth--;
            end++;
        }
        if(depth != 0) break;
        size_t closePos = end - 1;
        src.replace(pos, 6, "(log(");
        closePos -= 1;
        src.replace(closePos, 1, ") / log(10))");
    }
    return src;
}

void reload(){
    std::ifstream file;
    file.open(inputFile, std::ios::in);
    text.setString("");

    f.clear();
    f2.clear();
    while(!(file.eof()) && !file.fail()){
        std::string func;
        std::getline(file, func);
        if(func == "" || func.starts_with("#"))continue;

        std::string funcCopy = func;
        func = rewriteLog10(func);

        if(func.starts_with("y=")){
            func = func.substr(2);
            Lepton::CompiledExpression expression =
                Lepton::Parser::parse(func).optimize(constants).createCompiledExpression();
            try{
                double& xv = expression.getVariableReference("x");
            } catch(const std::exception&){
                std::cerr << "Ignoring function '" << funcCopy << "'" << std::endl;
                continue;
            }
            f.push_back(expression);
        } else{
            Lepton::CompiledExpression expression =
                Lepton::Parser::parse(func).optimize(constants).createCompiledExpression();
            try{
                double& xv = expression.getVariableReference("x");
                double& yv = expression.getVariableReference("y");
            } catch(const std::exception&){
                std::cerr << "Ignoring function '" << funcCopy << "'" << std::endl;
                continue;
            }
            f2.push_back(expression);
        }
        text.setString(text.getString() + funcCopy + "\n");
    }
    file.close();
    for(auto& expr : expressionArgs){
        if(expr == "" || expr.starts_with("#"))continue;

        std::string exprCopy = expr;
        expr = rewriteLog10(expr);

        if(expr.starts_with("y=")){
            auto e = expr.substr(2);
            Lepton::CompiledExpression expression =
                Lepton::Parser::parse(e).optimize(constants).createCompiledExpression();
            try{
                double& xv = expression.getVariableReference("x");
            } catch(const std::exception&){
                std::cerr << "Ignoring function '" << exprCopy << "'" << std::endl;
                continue;
            }
            f.push_back(expression);
        } else{
            Lepton::CompiledExpression expression =
                Lepton::Parser::parse(expr).optimize(constants).createCompiledExpression();
            try{
                double& xv = expression.getVariableReference("x");
                double& yv = expression.getVariableReference("y");
            } catch(const std::exception&){
                std::cerr << "Ignoring function '" << exprCopy << "'" << std::endl;
                continue;
            }
            f2.push_back(expression);
        }
        text.setString(text.getString() + exprCopy + "\n");
    }
}

void checkWatch(){
    if(!fs::exists(inputFile)) return;
    auto t = fs::last_write_time(inputFile);
    if(!watchInit){
        watchLastTime = t;
        watchInit = true;
        return;
    }
    if(t != watchLastTime){
        watchLastTime = t;
        reload();
        redraw();
    }
}

void appendX_Nth(float n, float cx, float cy){
    float sx = wwidth / 2.f + (n - offsetX) * (wwidth / 2.f / zoomX);
    pts.append(sf::Vertex(sf::Vector2f(sx, cy + 10), sf::Color::White));
    pts.append(sf::Vertex(sf::Vector2f(sx, cy - 10), sf::Color::White));
    float sx2 = wwidth / 2.f + (-n - offsetX) * (wwidth / 2.f / zoomX);
    pts.append(sf::Vertex(sf::Vector2f(sx2, cy + 10), sf::Color::White));
    pts.append(sf::Vertex(sf::Vector2f(sx2, cy - 10), sf::Color::White));
}
void appendY_Nth(float n, float cx, float cy){
    float sy = wheight / 2.f - (n - offsetY) * (wheight / 2.f / zoomY);
    pts.append(sf::Vertex(sf::Vector2f(cx + 10, sy), sf::Color::White));
    pts.append(sf::Vertex(sf::Vector2f(cx - 10, sy), sf::Color::White));
    float sy2 = wheight / 2.f - (-n - offsetY) * (wheight / 2.f / zoomY);
    pts.append(sf::Vertex(sf::Vector2f(cx + 10, sy2), sf::Color::White));
    pts.append(sf::Vertex(sf::Vector2f(cx - 10, sy2), sf::Color::White));
}

void redraw(){
    curve.clear();
    int idx = 0;
    for(auto& fun : f){
        curve.push_back(sf::VertexArray(sf::LineStrip));
        double& v1 = fun.getVariableReference("x");
        for(int x = 0; x <= resolution; x++){
            double norm = (double) x / resolution;      //   0..1
            double real = (norm - 0.5) * 2;             //  -1..1
            v1 = offsetX + real * zoomX;
            double r_result = (fun.evaluate() - offsetY) / zoomY;      //f(-1..1), scaled by zoomX => -1..1, scaled by zoomY
            double n_result = (r_result + 1) / 2;       //f(-1..1) =>  0..1

            curve.back().append(sf::Vertex(sf::Vector2f(
                (float) x / resolution * wwidth,
                wheight - (float) n_result * wheight),
                curveColors[idx]));
        }
        idx=(idx+1)%3;
    }
    for(auto& fun : f2){
        sf::VertexArray ar = sf::VertexArray(sf::Points);

        // Thread-local result buffers to avoid critical section
        std::vector<std::vector<sf::Vertex>> threadResults;

#pragma omp parallel
        {
            // One CompiledExpression copy per thread (cheap: move/copy once)
            auto localExpr = fun;
            double& v1 = localExpr.getVariableReference("x");
            double& v2 = localExpr.getVariableReference("y");

            // Thread-local buffer
            std::vector<sf::Vertex> localResults;
            localResults.reserve(1024);

#pragma omp for collapse(2) schedule(dynamic) nowait
            for(int i = 0; i <= resolution; i++){
                for(int j = 0; j <= resolution; j++){
                    v1 = offsetX + (i / (float)resolution - 0.5) * 2 * zoomX;
                    v2 = offsetY + (j / (float)resolution - 0.5) * 2 * zoomY;
                    if(abs(localExpr.evaluate()) < 0.005){
                        localResults.emplace_back(
                            sf::Vector2f((float)i / resolution * wwidth,
                                         wheight - (float)j / resolution * wheight),
                            sf::Color::Red);
                    }
                }
            }

#pragma omp critical
            {
                threadResults.push_back(std::move(localResults));
            }
        }

        // Merge thread-local results
        for(auto& buf : threadResults){
            for(auto& v : buf) ar.append(v);
        }
        curve.push_back(ar);
    }
    pts.clear();
    float ax = wwidth / 2.f + (0.f - offsetX) * (wwidth / 2.f / zoomX);
    float ay = wheight / 2.f - (0.f - offsetY) * (wheight / 2.f / zoomY);
    for(float i = 1; i <= zoomX; i++){
        appendX_Nth(i, ax, ay);
    }
    for(float i = 1; i <= zoomY; i++){
        appendY_Nth(i, ax, ay);
    }
    axis[0].position = sf::Vector2f(0, ay);
    axis[1].position = sf::Vector2f((float) wwidth, ay);
    axis[2].position = sf::Vector2f(ax, 0);
    axis[3].position = sf::Vector2f(ax, (float) wheight);
    std::stringstream str;
    str.precision(4);
    str << 0 + offsetX + (mx - wwidth / 2) / wwidth * zoomX * 2 << " "
        << 0 + offsetY + (my - wheight / 2) / wheight * zoomY * -2;
    mousePos.setString(str.str());
    mouseAxis[0].position.x = ax;
    mouseAxis[2].position.y = ay;
}

int main(int argc, char* argv[]){
    bool benchMode = false;
    for(int i = 1; i < argc; ++i){
        std::string arg = argv[i];
        auto take = [&](auto& out){
            if(i + 1 < argc){ out = argv[++i]; return true; }
            return false;
        };

        if(arg == "-h" || arg == "--help"){ printHelp(); exit(0); }
        else if(arg == "-f" || arg == "--input")                        take(inputFile);
        else if(arg == "-e" || arg == "--expression"){ if(i + 1 < argc) expressionArgs.push_back(argv[++i]); }
        else if(arg == "-o" || arg == "--output")                       take(outputFile);
        else if(arg == "--font")                                        take(fontFile);
        else if(arg == "-W" || arg == "--width"){ if(i + 1 < argc)      wwidth = std::stoi(argv[++i]); }
        else if(arg == "-H" || arg == "--height"){ if(i + 1 < argc)     wheight = std::stoi(argv[++i]); }
        else if(arg == "-z" || arg == "--zoom-x"){ if(i + 1 < argc)     zoomX = std::stof(argv[++i]); }
        else if(arg == "-Z" || arg == "--zoom-y"){ if(i + 1 < argc)     zoomY = std::stof(argv[++i]); }
        else if(arg == "-r" || arg == "--resolution"){ if(i + 1 < argc) resolution = std::stoi(argv[++i]); }
        else if(arg == "-b" || arg == "--bench")                        benchMode = true;
        else if(arg == "--frames"){ if(i + 1 < argc)                    benchFrames = std::stoi(argv[++i]); }
        else if(arg == "--no-axis")                                     showAxis = false;
        else if(arg == "--no-text")                                     showText = false;
        else if(arg == "--single"){ if(i + 1 < argc)                    singleFunc = std::stoi(argv[++i]); }
        else if(arg == "--watch")                                       watch = true;
        else{ std::cerr << "Ignoring unknown argument: " << arg << "\n";}
    }
    constants.insert({"pi",M_PI});
    constants.insert({"e",M_E});
    sf::Font font;
    if(!font.loadFromFile(fontFile)){
        std::cerr << "Could not load font from '" << fontFile << "'" << std::endl;
        exit(-2);
    }
    sf::RenderWindow window(sf::VideoMode(wwidth, wheight), "Plotter");
    window.setFramerateLimit(30);
    text = sf::Text("",font,20);
    text.setFillColor(sf::Color::White);
    text.setPosition(0,0);
    mousePos = sf::Text("", font, 20);
    mousePos.setFillColor(sf::Color::Red);

    reload();
    if(benchMode){
        long long timeTaken = 0;
        for(int i = 0; i < benchFrames; i++){
            std::chrono::time_point t1 = clk::now();
            redraw();
            std::chrono::time_point t2 = clk::now();
            timeTaken += (t2 - t1).count() / 1000000;
            std::cout << "Ran " << i+1 << "/" << benchFrames << std::endl;
        }
        timeTaken /= benchFrames;
        std::cout << "Redraw took " << timeTaken << " ms." << std::endl;
        exit(0);
    }
    redraw();

    int screen = -1;
    size_t r;
    while(window.isOpen()){
        sf::Event event;
        while(window.pollEvent(event)){
            if(event.type == sf::Event::Closed){
                window.close();
            } else if(event.type == sf::Event::KeyPressed){
                char key = event.key.code;
                if(key == sf::Keyboard::R){
                    reload();
                    redraw();
                } else if(key == sf::Keyboard::Left){
                    zoomX *= 2;
                    redraw();
                } else if(key == sf::Keyboard::Right){
                    zoomX /= 2;
                    redraw();
                } else if(key == sf::Keyboard::Up){
                    zoomY /= 2;
                    redraw();
                } else if(key == sf::Keyboard::Down){
                    zoomY *= 2;
                    redraw();
                } else if(key == sf::Keyboard::Add){
                    resolution *= 2;
                    redraw();
                } else if(key == sf::Keyboard::Subtract){
                    resolution /= 2;
                    redraw();
                } else if(key == sf::Keyboard::Q){
                    window.close();
                } else if(key == sf::Keyboard::Space){
                    r = resolution;
                    resolution = 8000;
                    redraw();
                    screen = 1;
                }
            } else if(event.type == sf::Event::MouseButtonPressed){
                if(event.mouseButton.button == sf::Mouse::Left){
                    panning = true;
                    panStartX = event.mouseButton.x;
                    panStartY = event.mouseButton.y;
                    dragDX = 0.f;
                    dragDY = 0.f;
                    panStartOffsetX = offsetX;
                    panStartOffsetY = offsetY;
                }
            } else if(event.type == sf::Event::MouseButtonReleased){
                if(event.mouseButton.button == sf::Mouse::Left && panning){
                    panning = false;
                    offsetX = panStartOffsetX - dragDX * 2.f * zoomX / wwidth;
                    offsetY = panStartOffsetY + dragDY * 2.f * zoomY / wheight;
                    dragDX = 0.f;
                    dragDY = 0.f;
                    redraw();
                }
            } else if(event.type == sf::Event::MouseMoved){
                float mousePosCorrectionX = 0.f, mousePosCorrectionY = 0.f;
                if(panning){
                    dragDX = (float)(event.mouseMove.x - panStartX);
                    dragDY = (float)(event.mouseMove.y - panStartY);
                    float ax = wwidth / 2.f + dragDX - (wwidth / 2.f / zoomX) * panStartOffsetX;
                    float ay = wheight / 2.f + dragDY + (wheight / 2.f / zoomY) * panStartOffsetY;
                    mouseAxis[0].position.x = ax;
                    mouseAxis[2].position.y = ay;
                    mousePosCorrectionX = -dragDX * 2.f * zoomX / wwidth;
                    mousePosCorrectionY = dragDY * 2.f * zoomY / wheight;
                }
                mx = (float) event.mouseMove.x;
                my = (float) event.mouseMove.y;
                mousePos.setPosition(mx + 10, my - 25);
                std::stringstream str;
                str.precision(4);
                str << mousePosCorrectionX + offsetX + (mx - wwidth / 2) / wwidth * zoomX * 2 << " "
                    << mousePosCorrectionY + offsetY + (my - wheight / 2) / wheight * zoomY * -2;
                mousePos.setString(str.str());
                mouseAxis[0].position.y = my;
                mouseAxis[1].position.y = my;
                mouseAxis[1].position.x = mx;
                mouseAxis[2].position.x = mx;
                mouseAxis[3].position.x = mx;
                mouseAxis[3].position.y = my;
            } else if(event.type == sf::Event::Resized){
                window.setView(sf::View(sf::FloatRect(0, 0, (float) event.size.width, (float) event.size.height)));
                wwidth = event.size.width;
                wheight = event.size.height;
                redraw();
            }
        }

        if(watch){
            checkWatch();
        }

        window.clear(sf::Color::Black);
        sf::Transform panTransform;
        panTransform.translate(dragDX, dragDY);
        sf::RenderStates panStates(panTransform);

        if(showAxis)
            window.draw(axis, panStates);
        if(singleFunc.has_value() && singleFunc.value() < (int)curve.size()){
            window.draw(curve[singleFunc.value()], panStates);
        } else{
            for(auto& curv : curve){
                window.draw(curv, panStates);
            }
        }
        if(showAxis){
            window.draw(pts, panStates);
            window.draw(mouseAxis);
        }
        if(showText){
            window.draw(text);
            window.draw(mousePos);
        }
        window.display();

        if(screen == 0){
            screen = -1;
            sf::Vector2u windowSize = window.getSize();
            sf::Texture texture;
            texture.create(windowSize.x, windowSize.y);
            texture.update(window);
            sf::Image screenshot = texture.copyToImage();
            screenshot.saveToFile(outputFile);
            resolution = r;
            redraw();
            std::cout << "Saved to " << outputFile << std::endl;
        } else if(screen > 0){ screen--; }
    }

    return 0;
}
void printHelp(){
    std::cout <<
        "Usage: FunctionProjector [options]\n"
        "\n"
        "  -f, --input <file>      Function definition file (default: function.txt)\n"
        "  -e, --expression <expr> Plot a function directly (e.g. 'y=sin(x)', repeatable)\n"
        "  -o, --output <file>     Screenshot path (default: screen.png)\n"
        "      --font <file>       TTF font (default: font.ttf)\n"
        "  -W, --width <n>         Window width (default: 1000)\n"
        "  -H, --height <n>        Window height (default: 600)\n"
        "  -z, --zoom-x <n>        Horizontal zoom (default: 6)\n"
        "  -Z, --zoom-y <n>        Vertical zoom (default: 3)\n"
        "  -r, --resolution <n>    Curve resolution (default: 1500)\n"
        "  -b, --bench             Benchmark redraw time and exit\n"
        "      --frames <n>        Benchmark batches (default: 3)\n"
        "      --no-axis           Hide axis lines\n"
        "      --no-text           Hide function overlay\n"
        "      --single <n>        Plot only function index n\n"
        "      --watch             Auto-reload when input changes\n"
        "  -h, --help              Show this help"
        << std::endl;
}