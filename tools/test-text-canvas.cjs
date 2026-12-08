const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const vm = require('node:vm');

const root = path.resolve(__dirname, '../generator/text-canvas');
const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'ps-menu-canvas-'));
const token = 'a'.repeat(32);
let watch, scan;
const localFs = {
    ...fs,
    watch: (_, callback) => { watch = callback; },
    readFileSync: (file, ...args) => file === path.join(root, 'connection.json')
        ? JSON.stringify({folder, token}) : fs.readFileSync(file, ...args)
};
const plugin = {};
vm.runInNewContext(fs.readFileSync(path.join(root, 'main.js'), 'utf8'), {
    exports: plugin, __dirname: root, Buffer, process,
    setInterval: (callback, wait) => { assert.equal(wait,150);scan=callback;return {unref(){}}; },
    require: name => name === 'fs' ? localFs : require(name)
});
let composite = {width: 0, height: 0, bitsPerChannel: 0, bounds: {left: 0, top: 0, right: 0, bottom: 0}};
const target = {doc: 7, layer: 9};
plugin.init({
    evaluateJSXString: async script => script.includes('var box=t.kind') ? 'point|1|2|0|0|1|0|0|0' : '7|9|5|4|3|1',
    getDocumentInfo: async () => ({layers: [
        {id: 10, visible: true, type: 'layer', index: 2},
        {id: 9, visible: true, type: 'textLayer', index: 1}
    ]}),
    getPixmap: async () => composite
});
const {session} = JSON.parse(fs.readFileSync(path.join(folder, 'ready.json'), 'utf8'));

async function request(id, notify=true, pixelFormat) {
    const name = `read-${id}.json`;
    fs.writeFileSync(path.join(folder, name), JSON.stringify({session, token, id, ...target,
        background: true, expires: Date.now() + 8000,
        ...(pixelFormat===undefined?{}:{pixel_format:pixelFormat})}));
    if(notify)watch('rename', name);else scan();
    await new Promise(setImmediate);
    return JSON.parse(fs.readFileSync(path.join(folder, `${id}.json`), 'utf8'));
}

(async () => {
    try {
        const emptyId = 'b'.repeat(32);
        const empty = await request(emptyId,true,'bgra');
        assert.equal(empty.error, undefined);
        assert.equal(empty.text_frame.wrap, false);
        assert.equal(empty.pixel_format, undefined);
        assert.deepEqual(fs.readFileSync(path.join(folder, `${emptyId}.rgba`)), Buffer.alloc(4 * 3 * 4));

        composite = {width: 1, height: 1, bitsPerChannel: 8, bounds: {left: 2, top: 1, right: 3, bottom: 2},
            getPixel: () => ({r: 23, g: 42, b: 19, a: 207})};
        const croppedId = 'c'.repeat(32);
        const cropped = await request(croppedId,true,'bgra');
        assert.equal(cropped.error, undefined);
        assert.equal(cropped.pixel_format, undefined);
        const expected = Buffer.alloc(4 * 3 * 4);
        expected.set([23, 42, 19, 207], 4 * (4 + 2));
        assert.deepEqual(fs.readFileSync(path.join(folder, `${croppedId}.rgba`)), expected);

        const getPixel4 = () => { throw Error('packed pixels should be read directly'); };
        composite = {...composite, channelCount: 4, bytesPerPixel: 4, rowBytes: 4, pixels: Buffer.from([207, 23, 42, 19]),
            getPixel4, getPixel: getPixel4};
        const packedId = 'e'.repeat(32);
        assert.equal((await request(packedId,false)).error, undefined);
        assert.deepEqual(fs.readFileSync(path.join(folder, packedId + '.rgba')), expected);

        const packedCrop = Buffer.from([
            207,23,42,19, 0,1,2,3, 127,190,8,99, 66,4,60,220
        ]);
        const bgraCrop = 'f'.repeat(32);
        composite = {...composite,width:2,height:2,rowBytes:8,pixels:packedCrop,
            bounds:{left:1,top:1,right:3,bottom:3}};
        const croppedReply = await request(bgraCrop,true,'bgra');
        assert.equal(croppedReply.error, undefined);
        assert.equal(croppedReply.pixel_format, 'bgra');
        assert.equal(typeof croppedReply.trace.pack_ms, 'number');
        assert.equal(fs.existsSync(path.join(folder, bgraCrop + '.rgba')), false);
        const bgraExpected = Buffer.alloc(4*3*4);
        bgraExpected.set([19,42,23,207, 3,2,1,0],20);
        bgraExpected.set([99,8,190,127, 220,60,4,66],36);
        assert.deepEqual(fs.readFileSync(path.join(folder,bgraCrop+'.bgra')), bgraExpected);
        assert.deepEqual(packedCrop, Buffer.from([
            207,23,42,19, 0,1,2,3, 127,190,8,99, 66,4,60,220
        ]));

        const fullRowId = '1'.repeat(32);
        composite = {...composite,width:4,height:1,rowBytes:16,pixels:packedCrop,
            bounds:{left:0,top:1,right:4,bottom:2}};
        const fullRow = await request(fullRowId,true,'bgra');
        assert.equal(fullRow.pixel_format, 'bgra');
        const rowExpected = Buffer.alloc(4*3*4);
        rowExpected.set([19,42,23,207, 3,2,1,0, 99,8,190,127, 220,60,4,66],16);
        assert.deepEqual(fs.readFileSync(path.join(folder,fullRowId+'.bgra')), rowExpected);

        const badStrideId = '2'.repeat(32);
        const paddedPixel = () => ({r:23,g:42,b:19});
        composite = {...composite,width:1,height:1,rowBytes:8,pixels:Buffer.alloc(8),
            getPixel:paddedPixel,getPixel4:paddedPixel,bounds:{left:2,top:1,right:3,bottom:2}};
        const badStride = await request(badStrideId,true,'bgra');
        assert.equal(badStride.error, undefined);
        assert.equal(badStride.pixel_format, undefined);
        const strideExpected = Buffer.alloc(4*3*4);
        strideExpected.set([23,42,19,255],24);
        assert.deepEqual(fs.readFileSync(path.join(folder,badStrideId+'.rgba')), strideExpected);

        const badFormatId = '3'.repeat(32);
        assert.match((await request(badFormatId,true,'argb')).error, /画布像素格式无效/);
        assert.equal(fs.existsSync(path.join(folder,badFormatId+'.rgba')),false);
        assert.equal(fs.existsSync(path.join(folder,badFormatId+'.bgra')),false);

        composite = {width: 1, height: 1, bitsPerChannel: 0};
        assert.match((await request('d'.repeat(32))).error, /画布边界属性无效/);
        console.log('Legacy RGBA, negotiated BGRA, transparent crops, and invalid pixel/layout guards passed.');
    } finally {
        for (const name of fs.readdirSync(folder)) fs.unlinkSync(path.join(folder, name));
        fs.rmdirSync(folder);
    }
})().catch(error => { console.error(error); process.exitCode = 1; });
