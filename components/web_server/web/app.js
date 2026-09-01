const statusRow = document.querySelector(".status-row");
const statusText = document.querySelector("#status");

const quaternionFields = {
    w: document.querySelector("#quaternion-w"),
    x: document.querySelector("#quaternion-x"),
    y: document.querySelector("#quaternion-y"),
    z: document.querySelector("#quaternion-z"),
};

const canvas = document.querySelector("#imu-canvas");
const context = canvas.getContext("2d");

const cubeVertices = [
    [-1, -1, -1],
    [ 1, -1, -1],
    [ 1,  1, -1],
    [-1,  1, -1],
    [-1, -1,  1],
    [ 1, -1,  1],
    [ 1,  1,  1],
    [-1,  1,  1],
];

const cubeFaces = [
    { vertices: [0, 1, 2, 3], color: "#29465f" },
    { vertices: [4, 5, 6, 7], color: "#42d392" },
    { vertices: [0, 3, 7, 4], color: "#367da2" },
    { vertices: [1, 5, 6, 2], color: "#e8a838" },
    { vertices: [0, 4, 5, 1], color: "#9d62d4" },
    { vertices: [3, 2, 6, 7], color: "#e36b6b" },
];

let targetQuaternion = { w: 1, x: 0, y: 0, z: 0 };
let displayedQuaternion = { ...targetQuaternion };

let socket = null;
let reconnectTimer = null;
let reconnectEnabled = true;

function setStatus(message, state) {
    statusText.textContent = message;
    statusRow.dataset.state = state;
}

function readQuaternion(message) {
    let data;

    try {
        data = JSON.parse(message);
    } catch {
        console.log("WebSocket-melding uten JSON:", message);
        return null;
    }

    const quaternion = {
        w: Number(data.w),
        x: Number(data.x),
        y: Number(data.y),
        z: Number(data.z),
    };

    if (!Object.values(quaternion).every(Number.isFinite)) {
        console.warn("Ugyldig quaternion mottatt:", data);
        return null;
    }

    return quaternion;
}

function displayQuaternion(quaternion) {
    for (const axis of ["w", "x", "y", "z"]) {
        quaternionFields[axis].textContent = quaternion[axis].toFixed(4);
    }

    // Sensoren og Canvas-visningen bruker motsatt retning rundt X og Y.
    targetQuaternion = {
        w: quaternion.w,
        x: -quaternion.x,
        y: -quaternion.y,
        z: quaternion.z,
    };
    window.latestQuaternion = quaternion;
}

function normaliseQuaternion(quaternion) {
    const length = Math.hypot(
        quaternion.w,
        quaternion.x,
        quaternion.y,
        quaternion.z,
    );

    if (length < 0.000001) {
        return { w: 1, x: 0, y: 0, z: 0 };
    }

    return {
        w: quaternion.w / length,
        x: quaternion.x / length,
        y: quaternion.y / length,
        z: quaternion.z / length,
    };
}

function smoothQuaternion(current, target, amount) {
    let adjustedTarget = target;
    const dot =
        current.w * target.w +
        current.x * target.x +
        current.y * target.y +
        current.z * target.z;

    // q og -q beskriver samme rotasjon. Velg den korteste veien.
    if (dot < 0) {
        adjustedTarget = {
            w: -target.w,
            x: -target.x,
            y: -target.y,
            z: -target.z,
        };
    }

    return normaliseQuaternion({
        w: current.w + (adjustedTarget.w - current.w) * amount,
        x: current.x + (adjustedTarget.x - current.x) * amount,
        y: current.y + (adjustedTarget.y - current.y) * amount,
        z: current.z + (adjustedTarget.z - current.z) * amount,
    });
}

function rotateVertex(vertex, quaternion) {
    const { w, x, y, z } = quaternion;
    const [vertexX, vertexY, vertexZ] = vertex;

    const matrix00 = 1 - 2 * (y * y + z * z);
    const matrix01 = 2 * (x * y - z * w);
    const matrix02 = 2 * (x * z + y * w);
    const matrix10 = 2 * (x * y + z * w);
    const matrix11 = 1 - 2 * (x * x + z * z);
    const matrix12 = 2 * (y * z - x * w);
    const matrix20 = 2 * (x * z - y * w);
    const matrix21 = 2 * (y * z + x * w);
    const matrix22 = 1 - 2 * (x * x + y * y);

    return [
        matrix00 * vertexX + matrix01 * vertexY + matrix02 * vertexZ,
        matrix10 * vertexX + matrix11 * vertexY + matrix12 * vertexZ,
        matrix20 * vertexX + matrix21 * vertexY + matrix22 * vertexZ,
    ];
}

function resizeCanvas() {
    const bounds = canvas.getBoundingClientRect();
    const pixelRatio = Math.min(window.devicePixelRatio || 1, 2);
    const width = Math.round(bounds.width * pixelRatio);
    const height = Math.round(bounds.height * pixelRatio);

    if (canvas.width !== width || canvas.height !== height) {
        canvas.width = width;
        canvas.height = height;
    }
}

function drawCube(quaternion) {
    resizeCanvas();
    context.clearRect(0, 0, canvas.width, canvas.height);

    const centreX = canvas.width / 2;
    const centreY = canvas.height / 2;
    const cubeScale = Math.min(canvas.width, canvas.height) * 0.28;
    const cameraDistance = 5;

    const rotatedVertices = cubeVertices.map((vertex) =>
        rotateVertex(vertex, quaternion)
    );

    const projectedVertices = rotatedVertices.map(([x, y, z]) => {
        const perspective = cameraDistance / (cameraDistance - z);

        return {
            x: centreX + x * cubeScale * perspective,
            y: centreY - y * cubeScale * perspective,
            z,
        };
    });

    const sortedFaces = cubeFaces
        .map((face) => ({
            ...face,
            depth: face.vertices.reduce(
                (sum, index) => sum + projectedVertices[index].z,
                0,
            ) / face.vertices.length,
        }))
        .sort((first, second) => first.depth - second.depth);

    for (const face of sortedFaces) {
        context.beginPath();

        face.vertices.forEach((vertexIndex, index) => {
            const vertex = projectedVertices[vertexIndex];

            if (index === 0) {
                context.moveTo(vertex.x, vertex.y);
            } else {
                context.lineTo(vertex.x, vertex.y);
            }
        });

        context.closePath();
        context.fillStyle = face.color;
        context.globalAlpha = 0.82;
        context.fill();
        context.globalAlpha = 1;
        context.strokeStyle = "#dce8f2";
        context.lineWidth = 2;
        context.stroke();
    }
}

function render() {
    displayedQuaternion = smoothQuaternion(
        displayedQuaternion,
        targetQuaternion,
        0.18,
    );

    drawCube(displayedQuaternion);
    requestAnimationFrame(render);
}

function connectWebSocket() {
    clearTimeout(reconnectTimer);
    setStatus("Kobler til ESP32 …", "connecting");

    const protocol = location.protocol === "https:" ? "wss" : "ws";
    socket = new WebSocket(`${protocol}://${location.host}/ws`);

    socket.addEventListener("open", () => {
        setStatus("WebSocket tilkoblet", "connected");

        // Den nåværende echo-handleren bruker denne som første testmelding.
        socket.send("ready");
    });

    socket.addEventListener("message", (event) => {
        if (typeof event.data !== "string") {
            console.warn("Forventet en WebSocket tekstmelding");
            return;
        }

        const quaternion = readQuaternion(event.data);
        if (quaternion !== null) {
            displayQuaternion(quaternion);
        }
    });

    socket.addEventListener("error", () => {
        setStatus("WebSocket-feil", "error");
    });

    socket.addEventListener("close", () => {
        socket = null;

        if (reconnectEnabled) {
            setStatus("Frakoblet – prøver igjen …", "error");
            reconnectTimer = setTimeout(connectWebSocket, 2000);
        }
    });
}

window.addEventListener("beforeunload", () => {
    reconnectEnabled = false;
    clearTimeout(reconnectTimer);
    socket?.close();
});

connectWebSocket();
requestAnimationFrame(render);
