/* Rasterize the supplied portrait SVGs for the RGB565 T-Display. Requires sharp. */
const {readFileSync, writeFileSync} = require('node:fs');
const {join} = require('node:path');
const sharp = require('sharp');

const WIDTH = 170, HEIGHT = 320;
const buffers = [], images = [], fonts = [];
let offset = 0;

function append(buffer) {
    const start = offset;
    buffers.push(buffer);
    offset += buffer.length;
    return start;
}

function prepare(name, focus) {
    let svg = readFileSync(join(__dirname, name + '.svg'), 'utf8').replace('>SSC/147<', '>SSC/C5<');
    if (name === 'monitor') {
        const start = svg.indexOf('<path d="M7 29');
        if (start < 0) throw new Error('Missing monitor artwork header');
        const rows = ['ANALOG VIDEO', 'DIGITAL VIDEO', 'CONTROL LINK', 'REMOTE ID'].map((label, row) => {
            const y = 66 + row * 49;
            return '<path d="M8 ' + y + ' H153 L164 ' + (y + 11) + ' V' + (y + 43) +
                ' H8Z" fill="#112019" stroke="#77552A"/><text x="14" y="' + (y + 13) +
                '" font-family="monospace" font-size="9" fill="#D09A4D">' + label + '</text>';
        }).join('');
        return svg.slice(0, start).replace('>VALE<', '>HOME<') +
            '<path d="M7 29 H155 L165 39 V52 H17 L7 42Z" stroke="#559768" fill="#101A12"/>' +
            rows + '<path d="M8 266 H164 V305 L156 314 H8Z" fill="#261F10" stroke="#A16C2D"/>' +
            '<text x="86" y="282" text-anchor="middle" fill="#C28A3E" font-family="monospace" font-size="8">BOOT TAP: NEXT PAGE</text></svg>';
    }
    if (name === 'settings' && focus !== undefined) {
            let row = 0;
            // Rows at y=90,121,152,183,214 (Apostle gallery inset layout).
            svg = svg.replace(/<path d="M8 (?:90|121|152|183|214) H154[^/]*\/>\s*<text [^>]*>[^<]*<\/text>\s*<text [^>]*>[^<]*<\/text>/g, part => {
                const selected = row++ === focus;
                return part.replace(/fill="(?:#B77D30|#182016)"/, selected ? 'fill="#B77D30"' : 'fill="#182016"')
                    .replace(/fill="(?:#080B09|#D5A15B)"/g, selected ? 'fill="#080B09"' : 'fill="#D5A15B"');
            });
            if (row !== 5) throw new Error('Expected five settings rows, got ' + row);
        }
    const dynamic = {
        monitor: ['ACTIVE', 'NORMAL', 'SYSTEM NORMAL', 'ONLINE'],
        event: ['ANALOG', 'VIDEO TRANSMISSION', '5806', 'FREQUENCY / MHz', 'CHANNEL: R5', 'CONFIDENCE: LIKELY'],
        notices: ['02 EVENT NOTICES', '02', 'ANALOG VIDEO', '5806 MHz', 'REMOTE ID', 'ID RECEIVED'],
        fault: ['STORAGE / OK'],
        rid: ['VALID', 'DEMO-001', 'DECODED', 'UNAVAILABLE'],
        spectrum: ['LIVE / PEAK HOLD: ON'],
        settings: [],
    };
    if (name === 'spectrum') {
        svg = svg.replace(/<path d="M8 167 [^>]+\/>/, '')
            .replace(/<rect x="[^"]+" y="[^"]+" width="4\.8" height="3\.9"[^>]*\/>/g, '');
    }
    return svg.replace(/<text\b[^>]*>([^<]*)<\/text>/g, (element, content) =>
        dynamic[name].includes(content) ? '' : element);
}

async function rasterize(name, focus) {
    const {data, info} = await sharp(Buffer.from(prepare(name, focus)))
        .resize(172, HEIGHT, {fit: 'fill'})
        .extract({left: 1, top: 0, width: WIDTH, height: HEIGHT})
        .removeAlpha().raw().toBuffer({resolveWithObject: true});
    if (info.channels !== 3) throw new Error('Expected RGB data');
    const encoded = Buffer.alloc(WIDTH * HEIGHT * 4);
    let length = 0, previous = -1, count = 0;
    function flush() {
        if (!count) return;
        encoded.writeUInt16LE(count, length);
        encoded.writeUInt16BE(previous, length + 2);
        length += 4;
    }
    for (let i = 0; i < data.length; i += 3) {
        const colour = ((data[i] & 248) << 8) | ((data[i + 1] & 252) << 3) | (data[i + 2] >> 3);
        if (colour !== previous || count === 65535) {
            flush();
            previous = colour;
            count = 0;
        }
        ++count;
    }
    flush();
    images.push(append(encoded.subarray(0, length)));
}

async function rasterizeFont(size, bold) {
    const advance = Math.round(size * 6);
    const width = Math.ceil(advance / 10) + 1, height = Math.ceil(size * 1.4);
    const sheetWidth = width * 16, sheetHeight = height * 6;
    const boxes = [];
    for (let i = 0; i < 95; ++i) {
        const glyph = String.fromCharCode(i + 32).replace(/[&<>]/g, value =>
            ({'&': '&amp;', '<': '&lt;', '>': '&gt;'})[value]);
        boxes.push('<text x="' + i % 16 * width + '" y="' + (Math.floor(i / 16) * height + size) +
                   '">' + glyph + '</text>');
    }
    const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="' + sheetWidth + '" height="' + sheetHeight +
        '" font-family="monospace" font-size="' + size + '" font-weight="' + (bold ? 'bold' : 'normal') +
        '" fill="white">' + boxes.join('') + '</svg>';
    const {data, info} = await sharp(Buffer.from(svg)).ensureAlpha().raw().toBuffer({resolveWithObject: true});
    const glyphBytes = Math.ceil(width * height / 2);
    const atlas = Buffer.alloc(95 * glyphBytes);
    for (let i = 0; i < 95; ++i) {
        const ox = i % 16 * width, oy = Math.floor(i / 16) * height;
        for (let y = 0; y < height; ++y) {
            for (let x = 0; x < width; ++x) {
                const pixel = y * width + x;
                const alpha = data[((oy + y) * sheetWidth + ox + x) * info.channels + 3] >> 4;
                atlas[i * glyphBytes + (pixel >> 1)] |= pixel % 2 ? alpha : alpha << 4;
            }
        }
    }
    fonts.push('    {' + [append(atlas), width, height, size, advance, glyphBytes].join(', ') + '}');
}

async function main() {
    for (const name of ['monitor', 'event', 'notices', 'fault', 'rid', 'spectrum']) await rasterize(name);
    for (let focus = 0; focus < 5; ++focus) await rasterize('settings', focus);
    for (const [size, bold] of [[7, false], [8, true], [9, false], [9, true], [10, false],
                                 [11, true], [12, false], [22, true], [25, true], [27, true], [34, true]]) {
        await rasterizeFont(size, bold);
    }
    writeFileSync(join(__dirname, 'art.bin'), Buffer.concat(buffers));
    writeFileSync(join(__dirname, 'art_index.h'),
        '/* Generated by apostle/generate.cjs. */\n' +
        'static const uint32_t apostle_images[] = {' + images.join(', ') + '};\n' +
        'static const apostle_font_t apostle_fonts[] = {\n' + fonts.join(',\n') + '\n};\n');
}

main().catch(error => { console.error(error); process.exitCode = 1; });
