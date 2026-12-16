<template>
  <h1>ESP Dashboard</h1>
  <p>{{ connected ? "Connected" : "Disconnected" }}</p>

  <p v-for="(col, name) in lights" :key="name">
    {{ capitalize(name) }} Color: {{ col }}
  </p>

  <p>Messages:</p>
  <ul>
    <li v-for="(msg, i) in messages" :key="i">
      {{ msg }}
    </li>
  </ul>
</template>

<script setup lang="ts">
import mqtt from "mqtt";

const capitalize = (str) =>
  str.charAt(0).toUpperCase() + str.slice(1).toLowerCase();

const messages = ref<string[]>([]);
const lights = ref<Record<string, string>>({
  light1: "",
  light2: "",
});
const connected = ref(false);

const client = mqtt.connect("ws://localhost:9001");
// const client = mqtt.connect("mqtt://test.mosquitto.org:8080");

client.on("connect", () => {
  console.log("CONNECTTED");
  client.subscribe("trafficlights/+/state", (err) => {
    if (err) {
      console.error("Subscription error:", err);
    }
  });
  connected.value = true;
});

client.on("close", () => {
  connected.value = false;
});

client.on("message", (topic, message) => {
  messages.value.push(`${topic} ${message.toString()}`);
  const name = topic.split("/")[1];
  lights.value[name] = capitalize(message.toString());
});

client.on("error", (err) => {
  console.error("Connection error:", err);
});
</script>
