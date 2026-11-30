// Source - https://stackoverflow.com/q/79343322
// Posted by Hoang Nguyen, modified by community. See post 'Timeline' for change history
// Retrieved 2026-11-16, License - CC BY-SA 4.0

import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 800
    height: 600

    Canvas {
        id: mainCanvas
        width: 800
        height: 600

        property var data: []

        onPaint: {
            //////////////////////set background color
            var b = getContext("2d");
            b.fillStyle = "blue";
            b.fillRect(0, 0, width, height);
            //////////////////////
            var ctx = mainCanvas.getContext("2d");
            var brushSize = 10;
            var brushBlurSize = 10;
            var r = brushSize + brushBlurSize;
            var d = r * 2;

            var len = data.length;
            for (var i = 0; i < len; ++i) {
                var p = data[i];
                var x = p[0];
                var y = p[1];
                var alpha = p[2];

                ctx.globalAlpha = alpha;
                ctx.drawImage(brushCanvas, x - r, y - r);

                var gradient = gradientCanvas.getContext("2d").getImageData(0, 0, 1, 256).data;
                var colorOffset = Math.floor(alpha * 255);
                var red = gradient[colorOffset * 4];
                var green = gradient[colorOffset * 4 + 1];
                var blue = gradient[colorOffset * 4 + 2];

                //Set fill color from gradient
                //ctx.fillStyle = "rgb(" + red + "," + green + "," + blue + ")";
                //ctx.fillRect(x - r, y - r, d, d);
            }
        }

        Component.onCompleted: {
            // Generate random data with alpha values
            /*for (var i = 0; i < 1000; ++i) {
                data.push([Math.random() * 400, Math.random() * 300, Math.random()]);
            }
            for (var i = 0; i < 100; ++i) {
                data.push([Math.random() * 20 + i / 2 + 100,
                    Math.random() * 20 + 200, Math.random()]);
            }
            for (var i = 0; i < 100; ++i) {
                data.push([Math.random() * 20 + i / 2 + 300,
                    Math.random() * 20 - i / 3 + 200, Math.random()]);
            }*/

            data.push([Math.random() * 20 + 300,
                Math.random() * 20 + 200, Math.random()]);
            mainCanvas.requestPaint();
        }
    }


    Canvas {
        id: brushCanvas
        width: 40
        height: 40

        onPaint: {
            
            
            var ctx = brushCanvas.getContext("2d");

            var brushSize = 10;
            var brushBlurSize = 10;
            var r = brushSize + brushBlurSize;
            var d = r * 2;

            brushCanvas.width = d;
            brushCanvas.height = d;

            ctx.shadowOffsetX = d;
            ctx.shadowBlur = brushBlurSize;
            ctx.shadowColor = "red";

            ctx.beginPath();
            ctx.arc(-r, r, brushSize, 0, Math.PI * 2, true);
            ctx.closePath();
            ctx.fill();
        }
    }

    Canvas {
        id: gradientCanvas
        x: 100
        width: 1
        height: 256

        onPaint: {
            var gr = gradientCanvas.getContext("2d");

            var levels = 256;

            var gradient = gr.createLinearGradient(0, 0, 0, levels);

            var gradientColors = {
                0.4: 'blue',
                0.5: 'cyan',
                0.6: 'lime',
                0.8: 'yellow',
                1.0: 'red'
            };

            for (var pos in gradientColors) {
                gradient.addColorStop(pos, gradientColors[pos]);
            }
///////////////////////////////////////////Comment out these 2 lines to get rid of the rainbow line.
            //gr.fillStyle = gradient;
            //gr.fillRect(0, 0, gradientCanvas.width, gradientCanvas.height);
///////////////////////////////////////////

            var gradientPixels = gr.getImageData(0, 0, 1, levels).data;

        }
    }
}

